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

#include "src/trace_processor/cloud/task_runner_proxy.h"

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <type_traits>
#include <utility>
#include <vector>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/ext/trace_processor/cloud/assigner.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/ext/trace_processor/cloud/session_shard.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "protos/perfetto/trace_processor/cloud/session.gen.h"
#include "protos/perfetto/trace_processor/cloud/session_shard.gen.h"
#include "src/trace_processor/cloud/manager_impl.h"
#include "src/trace_processor/cloud/session_shard_impl.h"
#include "src/trace_processor/cloud/worker_impl.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

TaskRunnerSessionProxy::TaskRunnerSessionProxy(
    base::TaskRunner* task_runner,
    Session* session,
    std::function<void()> destructor_fn,
    base::ThreadSafeWeakPtrFactory<Session::Callback> weak_ptr_factory)
    : Session(session->session_id()),
      task_runner_(task_runner),
      session_(session),
      destructor_fn_(std::move(destructor_fn)),
      weak_ptr_factory_(std::move(weak_ptr_factory)) {}

TaskRunnerSessionProxy::~TaskRunnerSessionProxy() {
  task_runner_->PostTask(destructor_fn_);
}

void TaskRunnerSessionProxy::ProcessRequest(const Request& proto) {
  session_->ProcessRequest(proto);
}

TaskRunnerSessionShardProxy::TaskRunnerSessionShardProxy(
    base::TaskRunner* task_runner,
    SessionShard* shard,
    std::function<void()> destructor_fn,
    base::ThreadSafeWeakPtrFactory<SessionShard::Callback> weak_ptr_factory)
    : SessionShard(shard->worker_id()),
      task_runner_(task_runner),
      shard_(shard),
      destructor_fn_(destructor_fn),
      weak_ptr_factory_(std::move(weak_ptr_factory)) {}

TaskRunnerSessionShardProxy::~TaskRunnerSessionShardProxy() {
  task_runner_->PostTask(destructor_fn_);
}

void TaskRunnerSessionShardProxy::ProcessRequest(const Request& proto) {
  shard_->ProcessRequest(proto);
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
