/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_ASSIGNER_IMPL_H_
#define SRC_TRACE_PROCESSOR_CLOUD_ASSIGNER_IMPL_H_

#include <vector>

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/trace_processor/cloud/assigner.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class TraceAssignerImpl : public TraceAssigner {
 public:
  explicit TraceAssignerImpl(std::vector<Worker*> workers);

  std::string GetWorkerForTrace(const std::string& trace) override;

  void IncrementTraceRefcount(const std::vector<std::string>& traces) override;
  void DecrementTraceRefcount(const std::vector<std::string>& traces) override;

 private:
  struct Assignment {
    Worker* worker = nullptr;
    uint32_t refcount = 0;
  };

  std::vector<Worker*> workers_;
  base::FlatHashMap<std::string, Assignment> assignments_;
  uint32_t worker_counter_ = 0;

  PERFETTO_THREAD_CHECKER(thread_checker_)
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_ASSIGNER_IMPL_H_
