/*
 * Copyright (C) 2024 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "src/tools/dummyperf/perf_event_fd.h"

#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <optional>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/utils.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::perf {

namespace {

// template <typename T>
// const char* ReadValue(T* value_out, const char* ptr) {
//   memcpy(value_out, reinterpret_cast<const void*>(ptr), sizeof(T));
//   return ptr + sizeof(T);
// }

// template <typename T>
// const char* ReadValues(T* out, const char* ptr, size_t num_values) {
//   size_t sz = sizeof(T) * num_values;
//   memcpy(out, reinterpret_cast<const void*>(ptr), sz);
//   return ptr + sz;
// }

static int perf_event_open(perf_event_attr* attr,
                           pid_t pid,
                           int cpu,
                           int group_fd,
                           unsigned long flags) {
  return static_cast<int>(
      syscall(__NR_perf_event_open, attr, pid, cpu, group_fd, flags));
}

}  // namespace

// static
base::StatusOr<std::unique_ptr<PerfEventFd>> PerfEventFd::PerfEventOpen(
    perf_event_attr attr,
    pid_t pid,
    int cpu,
    PerfEventFd* group_fd) {
  base::ScopedFile perf_fd{perf_event_open(
      &attr, pid, cpu, group_fd != nullptr ? group_fd->fd_.get() : -1,
      PERF_FLAG_FD_CLOEXEC)};
  if (!perf_fd) {
    return base::ErrnoStatus("perf_event_open");
  }
  return std::unique_ptr<PerfEventFd>(
      new PerfEventFd(attr, pid, cpu, group_fd, std::move(perf_fd)));
}

PerfEventFd::~PerfEventFd() {
  DestoryAuxBuffer();
  DestroyRingBuffer();
}

base::Status PerfEventFd::CreateRingBuffer(size_t data_page_count) {
  if (has_ring_buffer()) {
    return base::ErrStatus("RingBuffer already created");
  }
  if (!IsPowerOfTwo(data_page_count)) {
    return base::ErrStatus(
        "Expected data_page_count to be a power of 2, got %zu",
        data_page_count);
  }

  // mmap request is one page larger than the buffer size (for the metadata).
  size_t data_size = data_page_count * base::GetSysPageSize();
  size_t mmap_size = data_size + base::GetSysPageSize();

  // If PROT_WRITE, kernel won't overwrite unread samples.
  void* mmap_addr = mmap(nullptr, mmap_size, PROT_READ | PROT_WRITE,
                         MAP_SHARED, fd_.get(), 0);
  if (mmap_addr == MAP_FAILED) {
    return base::ErrStatus("mmap failed (errno: %d, %s)", errno,
                           strerror(errno));
  }

  mmap_size_ = mmap_size;
  // Expected layout is [ metadata page ] [ data pages ... ]
  metadata_page_ = reinterpret_cast<perf_event_mmap_page*>(mmap_addr);
  data_buffer_ = CircularBuffer(
      reinterpret_cast<char*>(mmap_addr) + base::GetSysPageSize(), data_size,
      &metadata_page_->data_head, &metadata_page_->data_tail);

  PERFETTO_CHECK(metadata_page_->data_offset == base::GetSysPageSize());
  PERFETTO_CHECK(metadata_page_->data_size == data_size);

  return base::OkStatus();
}

void PerfEventFd::DestroyRingBuffer() {
  PERFETTO_CHECK(!has_aux_buffer());
  if (!has_ring_buffer()) {
    return;
  }

  if (munmap(metadata_page_, mmap_size_) != 0) {
    PERFETTO_PLOG("failed munmap");
  }

  data_buffer_ = CircularBuffer();
  metadata_page_ = nullptr;
  mmap_size_ = 0;
}

base::Status PerfEventFd::CreateAuxBuffer(size_t aux_buffer_size) {
  if (!has_ring_buffer()) {
    return base::ErrStatus("Can not create AuxBuffer without a RingBuffer.");
  }

  if (!IsPowerOfTwo(aux_buffer_size)) {
    return base::ErrStatus(
        "Expected aux_buffer_size to be a power of 2, got %zu",
        aux_buffer_size);
  }

  metadata_page_->aux_offset = mmap_size_;
  metadata_page_->aux_size = aux_buffer_size;
  metadata_page_->aux_head = 0;
  metadata_page_->aux_tail = 0;

  void* mmap_addr =
      mmap(nullptr, aux_buffer_size, PROT_READ | PROT_WRITE, MAP_SHARED,
           fd_.get(), static_cast<off_t>(metadata_page_->aux_offset));
  if (mmap_addr == MAP_FAILED) {
    return base::ErrnoStatus("mmap");
  }

  aux_buffer_ =
      CircularBuffer(mmap_addr, aux_buffer_size,
                     &metadata_page_->aux_head, &metadata_page_->aux_tail);

  PERFETTO_CHECK(metadata_page_->aux_size == aux_buffer_size);

  return base::OkStatus();
}

void PerfEventFd::DestoryAuxBuffer() {
  if (!has_aux_buffer()) {
    return;
  }

  if (munmap(aux_buffer_.start(), aux_buffer_.size()) != 0) {
    PERFETTO_PLOG("failed munmap");
  }

  aux_buffer_ = CircularBuffer();
}

base::Status PerfEventFd::Enable() {
  if (ioctl(fd_.get(), PERF_EVENT_IOC_ENABLE, 0) < 0) {
    return base::ErrnoStatus("ioctl");
  }
  return base::OkStatus();
}

base::Status PerfEventFd::Disable() {
  if (ioctl(fd_.get(), PERF_EVENT_IOC_DISABLE, 0) < 0) {
    return base::ErrnoStatus("ioctl");
  }
  return base::OkStatus();
}

base::StatusOr<TscParams> PerfEventFd::ReadTscParams() {
  if (!metadata_page_) {
    return base::ErrStatus("Not attached to the ring buffer.");
  }
  TscParams params;
  ProtectedMetadataRead([&](){
		params.time_mult = metadata_page_->time_mult;
		params.time_shift = metadata_page_->time_shift;
		params.time_zero = metadata_page_->time_zero;
		params.time_cycles = metadata_page_->time_cycles;
		params.time_mask = metadata_page_->time_mask;
    params.cap_user_time_zero = metadata_page_->cap_user_time;
		params.cap_user_time_zero = metadata_page_->cap_user_time_zero;
		params.cap_user_time_short	= metadata_page_->cap_user_time_short;
  });

  return params;
}

base::StatusOr<uint64_t> PerfEventFd::GetId() {
  uint64_t id;
    if (ioctl(fd_.get(), PERF_EVENT_IOC_ID, &id) < 0) {
    return base::ErrnoStatus("ioctl");
  }
  return id;
}

//   bool PerfEventFd::PeekRecord(perf_event_header& header, char** start,
//   char** end){
//     return true;
//   }

//   bool PerfEventFd::SkipRecord() {
//         return true;
//   }

// RingBuffer::RingBuffer(RingBuffer&& other) noexcept
//     : metadata_page_(other.metadata_page_),
//       mmap_sz_(other.mmap_sz_),
//       data_buf_(other.data_buf_),
//       data_buf_sz_(other.data_buf_sz_) {
//   other.metadata_page_ = nullptr;
//   other.mmap_sz_ = 0;
//   other.data_buf_ = nullptr;
//   other.data_buf_sz_ = 0;
// }

// // See |perf_output_put_handle| for the necessary synchronization between the
// // kernel and this userspace thread (which are using the same shared memory,
// but
// // might be on different cores).
// // TODO(rsavitski): is there false sharing between |data_tail| and
// |data_head|?
// // Is there an argument for maintaining our own copy of |data_tail| instead
// of
// // reloading it?
// char* PerfRingBuffer::ReadRecordNonconsuming() {
//   static_assert(sizeof(std::atomic<uint64_t>) == sizeof(uint64_t), "");

//   PERFETTO_DCHECK(valid());

//   // |data_tail| is written only by this userspace thread, so we can safely
//   read
//   // it without any synchronization.
//   uint64_t read_offset = metadata_page_->data_tail;

//   // |data_head| is written by the kernel, perform an acquiring load such
//   that
//   // the payload reads below are ordered after this load.
//   uint64_t write_offset =
//       reinterpret_cast<std::atomic<uint64_t>*>(&metadata_page_->data_head)
//           ->load(std::memory_order_acquire);

//   PERFETTO_DCHECK(read_offset <= write_offset);
//   if (write_offset == read_offset)
//     return nullptr;  // no new data

//   size_t read_pos = static_cast<size_t>(read_offset & (data_buf_sz_ - 1));

//   // event header (64 bits) guaranteed to be contiguous
//   PERFETTO_DCHECK(read_pos <= data_buf_sz_ - sizeof(perf_event_header));
//   PERFETTO_DCHECK(0 == reinterpret_cast<size_t>(data_buf_ + read_pos) %
//                            alignof(perf_event_header));

//   perf_event_header* evt_header =
//       reinterpret_cast<perf_event_header*>(data_buf_ + read_pos);
//   uint16_t evt_size = evt_header->size;

//   // event wrapped - reconstruct it, and return a pointer to the buffer
//   if (read_pos + evt_size > data_buf_sz_) {
//     PERFETTO_DLOG("PerfRingBuffer: returning reconstructed event");

//     size_t prefix_sz = data_buf_sz_ - read_pos;
//     memcpy(&reconstructed_record_[0], data_buf_ + read_pos, prefix_sz);
//     memcpy(&reconstructed_record_[0] + prefix_sz, data_buf_,
//            evt_size - prefix_sz);
//     return &reconstructed_record_[0];
//   } else {
//     // usual case - contiguous sample
//     return data_buf_ + read_pos;
//   }
// }

// void PerfRingBuffer::Consume(size_t bytes) {
//   PERFETTO_DCHECK(valid());

//   // Advance |data_tail|, which is written only by this thread. The store of
//   the
//   // updated value needs to have release semantics such that the preceding
//   // payload reads are ordered before it. The reader in this case is the
//   kernel,
//   // which reads |data_tail| to calculate the available ring buffer capacity
//   // before trying to store a new record.
//   uint64_t updated_tail = metadata_page_->data_tail + bytes;
//   reinterpret_cast<std::atomic<uint64_t>*>(&metadata_page_->data_tail)
//       ->store(updated_tail, std::memory_order_release);
// }

}  // namespace perfetto::perf
