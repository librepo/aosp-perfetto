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
#include <utility>

#include "perfetto/ext/trace_processor/cloud/session_shard.h"
#include "src/trace_processor/cloud/session_shard_impl.h"
#include "src/trace_processor/cloud/task_runner_proxy.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

std::unique_ptr<Worker> Worker::CreateInstance(
    base::TaskRunner* task_runner,
    std::string worker_id,
    std::unique_ptr<Environment> env) {
  return std::unique_ptr<Worker>(
      new WorkerImpl(task_runner, std::move(worker_id), std::move(env)));
}

WorkerImpl::WorkerImpl(base::TaskRunner* task_runner,
                       std::string worker_id,
                       std::unique_ptr<Environment> env)
    : Worker(std::move(worker_id)),
      task_runner_(task_runner),
      env_(std::move(env)) {
  PERFETTO_DCHECK(task_runner->RunsTasksOnCurrentThread());
}

std::unique_ptr<SessionShard> WorkerImpl::NewSessionShard(
    SessionShard::Callback* callback) {
  return ExecuteAndGetOnTaskRunner(task_runner_, [this, callback] {
    PERFETTO_DCHECK_THREAD(thread_checker_);

    base::ThreadSafeWeakPtrFactory<SessionShard::Callback> weak_ptr_factory(
        callback);
    std::unique_ptr<SessionShardImpl> shard_impl(new SessionShardImpl(
        task_runner_, env_.get(), worker_id(), weak_ptr_factory.GetWeakPtr()));

    SessionShardImpl* shard_ptr = shard_impl.get();
    shards_.Insert(shard_ptr, std::move(shard_impl));
    return std::unique_ptr<SessionShard>(new TaskRunnerSessionShardProxy(
        task_runner_, shard_ptr,
        [this, shard_ptr]() { shards_.Erase(shard_ptr); },
        std::move(weak_ptr_factory)));
  });
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
