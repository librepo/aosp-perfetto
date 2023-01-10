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

#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/uuid.h"
#include "perfetto/ext/trace_processor/cloud/assigner.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/ext/trace_processor/cloud/manager_session.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "perfetto/ext/trace_processor/cloud/worker_session.h"
#include "src/trace_processor/cloud/manager_session_impl.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

std::unique_ptr<Manager> Manager::CreateInstance(
    std::vector<std::unique_ptr<Worker>> workers,
    std::unique_ptr<TraceAssigner> assigner) {
  return std::unique_ptr<Manager>(
      new ManagerImpl(std::move(workers), std::move(assigner)));
}

ManagerImpl::ManagerImpl(std::vector<std::unique_ptr<Worker>> workers,
                         std::unique_ptr<TraceAssigner> assigner)
    : assigner_(std::move(assigner)) {
  for (auto& worker : workers) {
    workers_.Insert(worker->worker_id(), std::move(worker));
  }
}

base::Future<std::unique_ptr<ManagerSession>> ManagerImpl::NewSession() {
  std::string session_id = base::Uuidv4().ToPrettyString();

  using SessionPtr = std::unique_ptr<WorkerSession>;
  using SessionFuture = base::Future<SessionPtr>;
  std::vector<SessionFuture> session_futs;
  for (auto it = workers_.GetIterator(); it; ++it) {
    session_futs.emplace_back(it.value()->NewSession(session_id));
  }
  return base::StreamFrom(std::move(session_futs))
      .Map([](SessionFuture fut) { return fut; })
      .Collect(base::VectorCollector<SessionPtr>())
      .ContinueWith([this, session_id](std::vector<SessionPtr> workers) {
        return std::unique_ptr<ManagerSession>(new ManagerSessionImpl(
            assigner_.get(), std::move(workers), session_id));
      });
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
