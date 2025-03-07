/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/trace_processor/read_trace_internal.h"

#include <fcntl.h>
#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <utility>

#include "perfetto/base/logging.h"
#include "perfetto/base/platform_handle.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/scoped_mmap.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/trace_processor/trace_processor.h"

#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::trace_processor {
namespace {

// 1MB chunk size seems the best tradeoff on a MacBook Pro 2013 - i7 2.8 GHz.
constexpr size_t kChunkSize = 1024ull * 1024;

bool ShouldTryMmap() {
#if PERFETTO_HAS_MMAP()
  char* no_mmap = getenv("TRACE_PROCESSOR_NO_MMAP");
  return !no_mmap || *no_mmap != '1';
#else
  return false;
#endif  // PERFETTO_HAS_MMAP()
}

base::StatusOr<uint64_t> ReadTraceUsingRead(
    TraceProcessor* tp,
    base::PlatformHandle fd,
    const std::function<void(uint64_t parsed_size)>& progress_callback) {
  uint64_t file_size = 0;
  // Load the trace in chunks using ordinary read().
  for (int i = 0;; i++) {
    if (progress_callback && i % 128 == 0)
      progress_callback(file_size);

    TraceBlob blob = TraceBlob::Allocate(kChunkSize);
    auto rsize = base::Read(fd, blob.data(), blob.size());
    if (rsize == 0)
      break;

    if (rsize < 0) {
      return base::ErrStatus("Reading trace file failed (errno: %d, %s)", errno,
                             strerror(errno));
    }

    file_size += static_cast<uint64_t>(rsize);
    TraceBlobView blob_view(std::move(blob), 0, static_cast<size_t>(rsize));
    RETURN_IF_ERROR(tp->Parse(std::move(blob_view)));
  }
  if (progress_callback) {
    progress_callback(file_size);
  }
  return file_size;
}

base::StatusOr<size_t> ReadFileUsingMmap(
    TraceProcessor* tp,
    base::ScopedMmap mapped,
    const std::function<void(uint64_t parsed_size)>& progress_callback) {
  size_t length = mapped.length();
  TraceBlobView whole_mmap(TraceBlob::FromMmap(std::move(mapped)));
  // Parse the file in chunks so we get some status update on stdio.
  static constexpr size_t kMmapChunkSize = 128ul * 1024 * 1024;
  size_t bytes_read = 0;
  while (bytes_read < length) {
    if (progress_callback) {
      progress_callback(bytes_read);
    }
    const auto bytes_read_z = static_cast<size_t>(bytes_read);
    size_t slice_size = std::min(length - bytes_read_z, kMmapChunkSize);
    TraceBlobView slice = whole_mmap.slice_off(bytes_read_z, slice_size);
    RETURN_IF_ERROR(tp->Parse(std::move(slice)));
    bytes_read += slice_size;
  }  // while (slices)
  if (progress_callback) {
    progress_callback(bytes_read);
  }
  return bytes_read;
}

}  // namespace

base::Status ReadTraceUnfinalized(
    TraceProcessor* tp,
    const char* filename,
    const std::function<void(uint64_t parsed_size)>& progress_callback) {
  uint64_t bytes_read = 0;
  if (ShouldTryMmap()) {
    base::ScopedMmap mapped = base::ReadMmapWholeFile(filename);
    if (mapped.IsValid()) {
      ASSIGN_OR_RETURN(bytes_read, ReadFileUsingMmap(tp, std::move(mapped),
                                                     progress_callback));
    } else {
      PERFETTO_LOG("Cannot use mmap on this system. Falling back on read()");
    }
  }  // if (use_mmap)

  if (bytes_read == 0) {
    base::ScopedFile fd(base::OpenFile(filename, O_RDONLY));
    if (!fd)
      return base::ErrStatus("Could not open trace file (path: %s)", filename);
    ASSIGN_OR_RETURN(bytes_read,
                     ReadTraceUsingRead(tp, *fd, progress_callback));
  }
  tp->SetCurrentTraceName(filename);
  return base::OkStatus();
}

base::Status ReadTraceUnfinalized(
    TraceProcessor* tp,
    base::ScopedFile file,
    const std::function<void(uint64_t parsed_size)>& progress_callback) {
  if (!ShouldTryMmap()) {
    return ReadTraceUsingRead(tp, *file, progress_callback).status();
  }
  base::ScopedMmap mapped = base::ReadMmapWholeFile(std::move(file));
  if (!mapped.IsValid()) {
    return base::ErrStatus(
        "Failed to read trace fd using mmap; not falling back to read() as fd "
        "is already closed.");
  }
  return ReadFileUsingMmap(tp, std::move(mapped), progress_callback).status();
}

}  // namespace perfetto::trace_processor
