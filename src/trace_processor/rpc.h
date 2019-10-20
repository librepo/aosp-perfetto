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

#ifndef SRC_TRACE_PROCESSOR_RPC_H_
#define SRC_TRACE_PROCESSOR_RPC_H_

#include <memory>
#include <vector>

#include <stddef.h>
#include <stdint.h>

#include "perfetto/trace_processor/status.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessor;

class Rpc {
 public:
  Rpc();
  ~Rpc();

  util::Status Parse(const uint8_t* data, size_t len);

  void NotifyEndOfFile();

  // Executes a SQL query and returns the results.
  // Input: RawQueryArgs proto-encoded bytes.
  // Output: RaqQueryResult proto-encoded bytes.
  void RawQuery(std::vector<uint8_t>* response,
                const uint8_t* request,
                size_t request_len);

 private:
  std::unique_ptr<TraceProcessor> trace_processor_;
  bool needs_recycling_ = true;
  int64_t t_parse_started_ = 0;
  size_t bytes_last_progress_ = 0;
  size_t bytes_parsed_ = 0;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_RPC_H_
