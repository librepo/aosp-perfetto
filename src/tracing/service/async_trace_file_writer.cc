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

#include "src/tracing/service/async_trace_file_writer.h"

#include <cinttypes>

#if !PERFETTO_BUILDFLAG(PERFETTO_OS_WIN) && \
    !PERFETTO_BUILDFLAG(PERFETTO_OS_NACL)
#include <sys/uio.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/tracing/core/trace_packet.h"
#include "src/tracing/service/async_tracing_session.h"

namespace perfetto {

AsyncTraceFileWriter::AsyncTraceFileWriter() = default;
AsyncTraceFileWriter::~AsyncTraceFileWriter() = default;

void AsyncTraceFileWriter::On(M_FileWriter_Initialize msg) {
  // TODO add an OnTermination listener on AsyncTracinSession? Think about who
  // handles the case of session terminating.
  trace_file_ = std::move(msg.trace_file);
  bytes_written_ = 0;
  max_file_size_bytes_ = msg.max_file_size_bytes > 0
                             ? msg.max_file_size_bytes
                             : std::numeric_limits<uint64_t>::max();

  period_ms_ = msg.write_period_ms;

  if (period_ms_) {
    // TODO copy the logic to harmonize the period.
    GetHandleToSelf().SendDelayed(M_FileWriter_PeriodicTick(), period_ms_);
  }
}
void AsyncTraceFileWriter::On(M_FileWriter_PeriodicTick) {
  if (!trace_file_) {
    // This can happen if we hit stop_writing_into_file below and close the fd.
    return;
  }

  // Setup the next tick.
  GetHandleToSelf().SendDelayed(M_FileWriter_PeriodicTick(), period_ms_);

  // This kicks the AsyncTracingSession which, in reaction, will send us a
  // M_FileWriter_ReadBuffersData with at most kWriteIntoFileChunkSize bytes.
  session_.Send(M_Session_ReadIntoFile());
}

void AsyncTraceFileWriter::On(M_FileWriter_ReadBuffersData msg) {
  if (!trace_file_) {
    // This can happen if we hit stop_writing_into_file below and close the fd.
    return;
  }

  // TODO what to do if the tracing session terminates? think about edge cases.
  bool stop_writing_into_file = false;

  std::vector<TracePacket>& packets = msg.packets;
  size_t total_slices = 0;
  for (const TracePacket& packet : packets) {
    total_slices += packet.slices().size();
  }
  // When writing into a file, the file should look like a root trace.proto
  // message. Each packet should be prepended with a proto preamble stating
  // its field id (within trace.proto) and size. Hence the addition below.
  const size_t max_iovecs = total_slices + packets.size();

  size_t num_iovecs = 0;
  std::unique_ptr<struct iovec[]> iovecs(new struct iovec[max_iovecs]);
  size_t num_iovecs_at_last_packet = 0;
  uint64_t bytes_about_to_be_written = 0;
  for (TracePacket& packet : packets) {
    std::tie(iovecs[num_iovecs].iov_base, iovecs[num_iovecs].iov_len) =
        packet.GetProtoPreamble();
    bytes_about_to_be_written += iovecs[num_iovecs].iov_len;
    num_iovecs++;
    for (const Slice& slice : packet.slices()) {
      // writev() doesn't change the passed pointer. However, struct iovec
      // take a non-const ptr because it's the same struct used by readv().
      // Hence the const_cast here.
      char* start = static_cast<char*>(const_cast<void*>(slice.start));
      bytes_about_to_be_written += slice.size;
      iovecs[num_iovecs++] = {start, slice.size};
    }

    if (bytes_written_ + bytes_about_to_be_written >= max_file_size_bytes_) {
      stop_writing_into_file = true;
      num_iovecs = num_iovecs_at_last_packet;
      break;
    }

    num_iovecs_at_last_packet = num_iovecs;
  }
  PERFETTO_DCHECK(num_iovecs <= max_iovecs);
  int fd = *trace_file_;

  uint64_t total_wr_size = 0;

  // writev() can take at most IOV_MAX entries per call. Batch them.
  constexpr size_t kIOVMax = IOV_MAX;
  for (size_t i = 0; i < num_iovecs; i += kIOVMax) {
    int iov_batch_size = static_cast<int>(std::min(num_iovecs - i, kIOVMax));
    ssize_t wr_size = PERFETTO_EINTR(writev(fd, &iovecs[i], iov_batch_size));
    if (wr_size <= 0) {
      PERFETTO_PLOG("writev() failed");
      stop_writing_into_file = true;
      break;
    }
    total_wr_size += static_cast<size_t>(wr_size);
  }

  bytes_written_ += total_wr_size;

  PERFETTO_DLOG("Draining into file, written: %" PRIu64 " KB, stop: %d",
                (total_wr_size + 1023) / 1024, stop_writing_into_file);

  if (msg.has_more && !stop_writing_into_file) {
    // If there is more data avialable, pull more.
    session_.Send(M_Session_ReadIntoFile());
  }

  if (stop_writing_into_file) {
    On(M_FileWriter_Stop());
  }
}

void AsyncTraceFileWriter::On(M_FileWriter_Stop) {
  if (trace_file_)
    base::FlushFile(*trace_file_);
  trace_file_.reset();
  Terminate(M_FileWriter_Teminated(bytes_written_));
}

}  // namespace perfetto
