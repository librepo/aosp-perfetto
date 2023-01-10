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

#include "src/trace_processor/cloud/worker_impl.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/trace_processor/cloud/worker_session.h"
#include "src/trace_processor/cloud/worker_session_impl.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

std::unique_ptr<Worker> Worker::CreateInstance(
    std::string worker_id,
    std::vector<base::TaskRunner*> trace_processor_task_runners,
    std::unique_ptr<Environment> env) {
  return std::unique_ptr<Worker>(new WorkerImpl(
      std::move(worker_id), trace_processor_task_runners, std::move(env)));
}

WorkerImpl::WorkerImpl(
    std::string worker_id,
    std::vector<base::TaskRunner*> trace_processor_task_runners,
    std::unique_ptr<Environment> env)
    : Worker(std::move(worker_id)),
      trace_processor_task_runners_(std::move(trace_processor_task_runners)),
      env_(std::move(env)) {}

base::Future<std::unique_ptr<WorkerSession>> WorkerImpl::NewSession(
    const std::string& session_id) {
  return std::unique_ptr<WorkerSession>(new WorkerSessionImpl(
      worker_id(), session_id, trace_processor_task_runners_, env_.get()));
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
