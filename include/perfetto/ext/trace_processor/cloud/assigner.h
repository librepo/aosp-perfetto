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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_ASSIGNER_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_ASSIGNER_H_

#include "perfetto/base/task_runner.h"

#include <memory>
#include <string>

namespace perfetto {
namespace trace_processor {
namespace cloud {

class Worker;

class TraceAssigner {
 public:
  static std::unique_ptr<TraceAssigner> CreateInstance(std::vector<Worker*>);

  virtual ~TraceAssigner();

  virtual std::string GetWorkerForTrace(const std::string& trace) = 0;

  virtual void IncrementTraceRefcount(
      const std::vector<std::string>& traces) = 0;

  virtual void DecrementTraceRefcount(
      const std::vector<std::string>& traces) = 0;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_ASSIGNER_H_
