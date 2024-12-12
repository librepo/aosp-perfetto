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

#ifndef SRC_TOOLS_DUMMYPERF_SESSION_H_
#define SRC_TOOLS_DUMMYPERF_SESSION_H_

#include <cstdint>
#include <memory>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/unix_task_runner.h"
#include "src/tools/dummyperf/perf_event_fd.h"
namespace perfetto::perf {

class Session {
 public:
  static base::Status CollectSpe(uint32_t tid,
                                 uint32_t cpu,
                                 base::ScopedFile out_fd,base::ScopedFile raw_fd);

 private:
  Session(std::unique_ptr<PerfEventFd> event_fd,
          base::ScopedFile out_fd,
          base::ScopedFile raw_fd,
          std::string aux_info)
      : event_fd_(std::move(event_fd)),
        out_fd_(std::move(out_fd)),
        raw_fd_(std::move(raw_fd)),
        aux_info_(std::move(aux_info)) {}
  base::Status Run();
  void OnEvent();

  void Ping(base::UnixTaskRunner& tr);

  base::Status WriteHeader();
  base::Status UpdateHeader();
  void EmitTimeConv();

  size_t ReadData();

  std::unique_ptr<PerfEventFd> event_fd_;
  base::ScopedFile out_fd_;
  base::ScopedFile raw_fd_;
  std::string aux_info_;
  ssize_t data_start_offset_;
};

}  // namespace perfetto::perf

#endif  // SRC_TOOLS_DUMMYPERF_SESSION_H_
