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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_INSTRUMENTS_ROW_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_INSTRUMENTS_ROW_H_

#include <cstdint>
#include <string>
#include <vector>

namespace perfetto::trace_processor::instruments_importer {

struct Binary {
  std::string path;
  std::string uuid;
  long long load_addr = 0;
  long long max_addr = 0;
};

struct Frame {
  long long addr = 0;
  std::shared_ptr<Binary> binary;
};

struct Process {
  int pid = 0;
  std::string fmt;
};

struct Thread {
  int tid = 0;
  std::string fmt;
  std::shared_ptr<Process> process;
};

struct Row {
  int64_t timestamp_;
  uint32_t core_id;
  std::shared_ptr<Thread> thread;
  std::shared_ptr<std::vector<std::shared_ptr<Frame>>> backtrace;
};

}  // namespace perfetto::trace_processor::instruments_importer

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_INSTRUMENTS_ROW_H_
