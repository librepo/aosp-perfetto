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

#ifndef SRC_TRACING_SERVICE_ASYNC_TRACE_FILE_WRITER_H_
#define SRC_TRACING_SERVICE_ASYNC_TRACE_FILE_WRITER_H_

#include <cstdint>
#include <limits>

#include "perfetto/ext/base/async.h"
// #include "perfetto/base/logging.h"
#include "perfetto/ext/base/scoped_file.h"
#include "src/tracing/service/async_messages.h"
// #include "perfetto/ext/base/thread_checker.h"
// #include "perfetto/ext/tracing/core/basic_types.h"
// #include "perfetto/tracing/core/forward_decls.h"
// #include "perfetto/tracing/core/trace_config.h"

namespace perfetto {

class AsyncTracingSession;

// When the tracing session uses write_into_file==true (i.e. the writes are done
// directly by traced rather than being passed back to the Consumer via IPC)
// this task takes care of the I/O. This task usually lives on another thread
// so I/O blockage doesn't stall traced's main thread.
class AsyncTraceFileWriter
    : public base::AsyncTask<AsyncTraceFileWriter, M_FileWriter_Teminated> {
 public:
  AsyncTraceFileWriter();
  ~AsyncTraceFileWriter() override;
  void On(M_FileWriter_Initialize);
  void On(M_FileWriter_PeriodicTick);
  void On(M_FileWriter_ReadBuffersData);
  void On(M_FileWriter_Stop);

 private:
  base::AsyncHandle<AsyncTracingSession> session_;
  base::ScopedFile trace_file_;
  uint64_t max_file_size_bytes_ = std::numeric_limits<uint64_t>::max();
  uint64_t bytes_written_ = 0;
  uint32_t period_ms_ = 0;
};

}  // namespace perfetto

#endif  // SRC_TRACING_SERVICE_ASYNC_TRACE_FILE_WRITER_H_
