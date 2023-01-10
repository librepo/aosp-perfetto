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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_MANAGER_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_MANAGER_H_

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/trace_processor/cloud/manager_session.h"

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

namespace perfetto {
namespace trace_processor {
namespace cloud {

class Worker;
class TraceAssigner;

class Manager {
 public:
  static std::unique_ptr<Manager> CreateInstance(
      std::vector<std::unique_ptr<Worker>>,
      std::unique_ptr<TraceAssigner>);

  virtual ~Manager();

  virtual base::Future<std::unique_ptr<ManagerSession>> NewSession() = 0;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_MANAGER_H_
