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

#include "src/trace_processor/cloud/manager_impl.h"

#include <memory>
#include <utility>

#include "perfetto/ext/base/thread_safe_weak_ptr.h"
#include "perfetto/ext/base/uuid.h"
#include "perfetto/ext/trace_processor/cloud/assigner.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/ext/trace_processor/cloud/session_shard.h"
#include "src/trace_processor/cloud/session_impl.h"
#include "src/trace_processor/cloud/session_shard_impl.h"
#include "src/trace_processor/cloud/task_runner_proxy.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

std::unique_ptr<Manager> Manager::CreateInstance(
    base::TaskRunner* task_runner,
    std::vector<std::unique_ptr<Worker>> workers,
    std::unique_ptr<TraceAssigner> assigner) {
  return std::unique_ptr<Manager>(
      new ManagerImpl(task_runner, std::move(workers), std::move(assigner)));
}

ManagerImpl::ManagerImpl(base::TaskRunner* task_runner,
                         std::vector<std::unique_ptr<Worker>> workers,
                         std::unique_ptr<TraceAssigner> assigner)
    : task_runner_(task_runner), assigner_(std::move(assigner)) {
  PERFETTO_DCHECK(task_runner->RunsTasksOnCurrentThread());

  for (auto& worker : workers) {
    workers_.Insert(worker->worker_id(), std::move(worker));
  }
}

std::unique_ptr<Session> ManagerImpl::NewSession(Session::Callback* callback) {
  return ExecuteAndGetOnTaskRunner(task_runner_, [this, callback] {
    PERFETTO_DCHECK_THREAD(thread_checker_);

    base::ThreadSafeWeakPtrFactory<Session::Callback> weak_ptr_factory(
        callback);
    std::unique_ptr<SessionImpl> session_impl(new SessionImpl(
        task_runner_, assigner_.get(), workers_,
        base::Uuidv4().ToPrettyString(), weak_ptr_factory.GetWeakPtr()));

    SessionImpl* session_ptr = session_impl.get();
    sessions_.Insert(session_ptr, std::move(session_impl));
    return std::unique_ptr<Session>(new TaskRunnerSessionProxy(
        task_runner_, session_ptr,
        [this, session_ptr]() { sessions_.Erase(session_ptr); },
        std::move(weak_ptr_factory)));
  });
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
