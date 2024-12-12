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

#ifndef SRC_TOOLS_DUMMYPERF_PERF_EVENT_FD_H_
#define SRC_TOOLS_DUMMYPERF_PERF_EVENT_FD_H_

#include <linux/perf_event.h>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string_view>
#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/public/compiler.h"

namespace perfetto::perf {

constexpr uint32_t PERF_AUXTRACE_UNKNOWN = 0;
constexpr uint32_t PERF_AUXTRACE_INTEL_PT = 1;
constexpr uint32_t PERF_AUXTRACE_INTEL_BTS = 2;
constexpr uint32_t PERF_AUXTRACE_CS_ETM = 3;
constexpr uint32_t PERF_AUXTRACE_ARM_SPE = 4;
constexpr uint32_t PERF_AUXTRACE_S390_CPUMSF = 5;
constexpr uint32_t PERF_AUXTRACE_HISI_PTT = 6;

template <typename T>
bool IsPowerOfTwo(T v) {
  return (v != 0 && ((v & (v - 1)) == 0));
}

struct TscParams {
  uint16_t time_shift;
  uint32_t time_mult;
  uint64_t time_offset;
  uint64_t time_zero;
  uint64_t time_cycles;
  uint64_t time_mask;
  bool cap_user_time;        // time_{shift,mult,offset} are valid
  bool cap_user_time_zero;   // time_zero is valid
  bool cap_user_time_short;  // time_{cycle,mask} are valid

  uint64_t ConvertTscToPerfTime(uint64_t cycles) const {
    PERFETTO_CHECK(cap_user_time);
    uint64_t quot, rem;

    if (cap_user_time_short) {
      cycles = time_cycles + ((cycles - time_cycles) & time_mask);
    }

    quot = cycles >> time_shift;
    rem = cycles & ((uint64_t(1) << time_shift) - 1);
    return time_zero + quot * time_mult + ((rem * time_mult) >> time_shift);
  }
};

class PerfEventFd {
 public:
  static base::StatusOr<std::unique_ptr<PerfEventFd>> PerfEventOpen(
      perf_event_attr attr,
      pid_t pid,
      int cpu,
      PerfEventFd* group_fd);

  ~PerfEventFd();

  const perf_event_attr& attr() { return attr_; }
  pid_t pid() const { return pid_; }
  int cpu() const { return cpu_; }
  PerfEventFd* group_fd() const { return group_fd_; }
  int fd() const { return fd_.get(); }

  base::StatusOr<uint64_t> GetId();

  base::Status CreateRingBuffer(size_t data_page_count);
  void DestroyRingBuffer();
  bool has_ring_buffer() const { return data_buffer_.is_valid(); }

  base::Status CreateAuxBuffer(size_t aux_buffer_size);
  void DestoryAuxBuffer();
  bool has_aux_buffer() const { return aux_buffer_.is_valid(); }

  template <typename Callback>
  void PeakRingData(Callback cb) {
    data_buffer_.PeakData(std::move(cb));
  }

  void ConsumeRingData(size_t size) { data_buffer_.Consume(size); }

  template <typename Callback>
  void PeakAuxData(Callback cb) {
    aux_buffer_.PeakData(std::move(cb));
  }

  void ConsumeAuxData(size_t size) { aux_buffer_.Consume(size); }

  base::Status Enable();
  base::Status Disable();

  base::StatusOr<TscParams> ReadTscParams();

 private:
  class CircularBuffer {
   public:
    CircularBuffer() {}
    CircularBuffer(void* start,
                   size_t size,
                   __u64* head_offset,
                   __u64* tail_offset)
        : start_(reinterpret_cast<char*>(start)),
          size_(size),
          head_offset_(reinterpret_cast<std::atomic<uint64_t>*>(head_offset)),
          tail_offset_(reinterpret_cast<std::atomic<uint64_t>*>(tail_offset)) {
      static_assert(std::atomic<uint64_t>::is_always_lock_free);
      static_assert(sizeof(std::atomic<uint64_t>) == sizeof(uint64_t));
      PERFETTO_CHECK(IsPowerOfTwo(size));
    }

    void* start() const { return start_; }

    size_t size() const { return size_; }

    bool is_valid() const { return start_ != nullptr; }

    template <typename Callback>
    void PeakData(Callback cb) {
      uint64_t read_offset = tail_offset_->load(std::memory_order_relaxed);
      uint64_t write_offset = head_offset_->load(std::memory_order_acquire);

      if (write_offset <= read_offset) {
        return;
      }

      uint64_t start_offset = read_offset & (size_ - 1);
      uint64_t end_offset = write_offset & (size_ - 1);

      if (PERFETTO_UNLIKELY(end_offset <= start_offset)) {
        cb(read_offset,
           std::string_view(start_ + start_offset, size_ - start_offset));
        read_offset += size_ - start_offset;
        start_offset = 0;
      }

      if (end_offset - start_offset != 0) {
        cb(read_offset, std::string_view(start_ + start_offset, end_offset - start_offset));
      }
    }

    void Consume(size_t size) {
      if (size == 0) {
        return;
      }
      uint64_t read_offset = tail_offset_->load(std::memory_order_relaxed);
      read_offset += size;
      tail_offset_->store(read_offset, std::memory_order_release);
    }

   private:
    char* start_ = nullptr;
    size_t size_ = 0;
    std::atomic<uint64_t>* head_offset_ = nullptr;
    std::atomic<uint64_t>* tail_offset_ = nullptr;
  };

  PerfEventFd(perf_event_attr attr,
              pid_t pid,
              int cpu,
              PerfEventFd* group_fd,
              base::ScopedFile fd)
      : attr_((std::move(attr))),
        pid_(pid),
        cpu_(cpu),
        group_fd_(group_fd),
        fd_(std::move(fd)) {}

  template <typename Callback>
  void ProtectedMetadataRead(Callback cb) {
    while (true) {
      uint32_t lock =
          reinterpret_cast<std::atomic<uint32_t>*>(&metadata_page_->lock)
              ->load(std::memory_order_relaxed);
      std::atomic_thread_fence(std::memory_order_acquire);
      cb();
      std::atomic_thread_fence(std::memory_order_release);
      if (reinterpret_cast<std::atomic<uint32_t>*>(&metadata_page_->lock)
              ->load(std::memory_order_relaxed) == lock && (lock & 1) == 0) {
        break;
      }
    }
  }

  perf_event_attr attr_;
  pid_t pid_;
  int cpu_;
  PerfEventFd* group_fd_;
  base::ScopedFile fd_;

  // Points at the start of the mmap'd region.
  perf_event_mmap_page* metadata_page_ = nullptr;

  // Size of the mmap'd region (1 metadata page + data_buf_sz_).
  size_t mmap_size_ = 0;

  CircularBuffer data_buffer_;
  CircularBuffer aux_buffer_;
};

}  // namespace perfetto::perf

#endif  // SRC_TOOLS_DUMMYPERF_PERF_EVENT_FD_H_
