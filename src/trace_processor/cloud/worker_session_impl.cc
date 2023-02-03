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
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/threading/thread_pool.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "src/trace_processor/cloud/task_runner_rpc_handler.h"
#include "src/trace_processor/cloud/trace_processor_rpc_handler.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

std::unique_ptr<Session> Session::CreateWorkerInstance(
    base::ThreadPool* thread_pool,
    std::unique_ptr<Environment> env) {
  return std::unique_ptr<Session>(
      new WorkerSessionImpl(thread_pool, std::move(env)));
}
WorkerSessionImpl::WorkerSessionImpl(base::ThreadPool* thread_pool,
                                     std::unique_ptr<Environment> env)
    : thread_pool_(thread_pool), env_(std::move(env)) {}

base::Future<base::Status> WorkerSessionImpl::SetTraces(
    const std::vector<std::string>& traces) {
  // TODO(lalitm): add support for when we have traces already loaded in this
  // shard (i.e. we are rebalancing between the shards).
  PERFETTO_CHECK(tp_handlers_.size() == 0);

  std::vector<base::Stream<base::Status>> load_streams;
  for (uint32_t i = 0; i < traces.size(); ++i) {
    const std::string& trace = traces[i];
    auto file_stream_or = env_->ReadFile(trace);
    if (!file_stream_or.ok()) {
      return base::ErrStatus("Unable to read file for trace %s: %s",
                             trace.c_str(),
                             file_stream_or.status().c_message());
    }

    auto it_and_inserted = tp_handlers_.Insert(
        trace, std::unique_ptr<TraceProcessorRpcHandler>(
                   new TaskRunnerRpcHandler(trace, thread_pool_)));
    if (!it_and_inserted.second) {
      return base::ErrStatus("Trace %s is already open", trace.c_str());
    }
    load_streams.emplace_back(StreamFromFuture(
        it_and_inserted.first->get()->LoadTrace(std::move(*file_stream_or))));
  }
  return base::FlattenStreams(std::move(load_streams))
      .Collect(base::AllOkCollector());
}

base::Stream<base::StatusOr<RpcResponse>> WorkerSessionImpl::TraceProcessorRpc(
    const uint8_t* data,
    uint32_t size) {
  std::vector<base::Stream<base::StatusOr<RpcResponse>>> streams;
  for (auto it = tp_handlers_.GetIterator(); it; ++it) {
    streams.emplace_back(it.value()->TraceProcessorRpc(data, size));
  }
  return base::FlattenStreams(std::move(streams));
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
