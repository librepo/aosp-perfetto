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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_WORKER_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_WORKER_H_

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/trace_processor/cloud/worker_session.h"

#include <functional>
#include <memory>

namespace perfetto {
namespace trace_processor {
namespace cloud {

class Environment;

class Worker {
 public:
  static std::unique_ptr<Worker> CreateInstance(
      std::string worker_id,
      std::vector<base::TaskRunner*> trace_processor_task_runners,
      std::unique_ptr<Environment>);

  explicit Worker(std::string worker_id) : worker_id_(std::move(worker_id)) {}
  virtual ~Worker();

  virtual base::Future<std::unique_ptr<WorkerSession>> NewSession(
      const std::string& session_id) = 0;

  const std::string& worker_id() const { return worker_id_; }

 private:
  std::string worker_id_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_WORKER_H_
