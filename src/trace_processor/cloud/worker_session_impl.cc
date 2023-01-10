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

#include "src/trace_processor/cloud/worker_session_impl.h"

#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "src/trace_processor/cloud/task_runner_rpc_handler.h"
#include "src/trace_processor/cloud/trace_processor_rpc_handler.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

WorkerSessionImpl::WorkerSessionImpl(
    std::string worker_id,
    std::string session_id,
    std::vector<base::TaskRunner*> handler_task_runner_pool,
    Environment* env)
    : WorkerSession(std::move(worker_id), std::move(session_id)),
      handler_task_runner_pool_(std::move(handler_task_runner_pool)),
      env_(env) {}

base::Future<base::Status> WorkerSessionImpl::SetTraces(
    const std::vector<std::string>& traces) {
  if (session_id_.empty()) {
    return base::ErrStatus("Session on worker %s not initialized",
                           worker_id().c_str());
  }

  // TODO(lalitm): add support for when we have traces already loaded in this
  // shard (i.e. we are rebalancing between the shards).
  PERFETTO_CHECK(tp_handlers_.size() == 0);

  std::vector<base::Future<base::Status>> load_futures;
  for (uint32_t i = 0; i < traces.size(); ++i) {
    const std::string& trace = traces[i];
    uint32_t task_runner_idx = i % handler_task_runner_pool_.size();
    base::TaskRunner* task_runner = handler_task_runner_pool_[task_runner_idx];

    auto it_and_inserted = tp_handlers_.Insert(
        trace, std::unique_ptr<TraceProcessorRpcHandler>(
                   new TaskRunnerRpcHandler(trace, task_runner)));
    PERFETTO_CHECK(it_and_inserted.second);

    auto file_stream = env_->ReadFile(trace);
    if (!file_stream) {
      return base::ErrStatus("Unable to open file for trace %s", trace.c_str());
    }
    load_futures.emplace_back(
        it_and_inserted.first->get()->LoadTrace(std::move(*file_stream)));
  }
  return base::StreamFrom(std::move(load_futures))
      .Map([](base::Future<base::Status> fut) { return fut; })
      .Collect(base::AllOkCollector());
}

base::Stream<RpcResponse> WorkerSessionImpl::TraceProcessorRpc(
    const uint8_t* data,
    uint32_t size) {
  std::vector<base::Stream<RpcResponse>> streams;
  for (auto it = tp_handlers_.GetIterator(); it; ++it) {
    streams.emplace_back(it.value()->TraceProcessorRpc(data, size));
  }
  return base::FlattenStreams(std::move(streams));
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
