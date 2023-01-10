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

#include "src/trace_processor/cloud/manager_session_impl.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/trace_processor/cloud/assigner.h"
#include "perfetto/ext/trace_processor/cloud/manager_session.h"
#include "perfetto/ext/trace_processor/cloud/worker_session.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

ManagerSessionImpl::ManagerSessionImpl(
    TraceAssigner* assigner,
    std::vector<std::unique_ptr<WorkerSession>> worker_sessions,
    std::string session_id)
    : ManagerSession(std::move(session_id)), assigner_(assigner) {
  for (auto& worker_session : worker_sessions) {
    std::string worker_id = worker_session->worker_id();
    worker_sessions_.Insert(std::move(worker_id), std::move(worker_session));
  }
}

ManagerSessionImpl::~ManagerSessionImpl() {
  assigner_->DecrementTraceRefcount(traces_);
}

base::Future<base::Status> ManagerSessionImpl::Init(
    const std::vector<std::string>& traces) {
  traces_ = traces;
  assigner_->IncrementTraceRefcount(traces);

  base::FlatHashMap<std::string, std::vector<std::string>> assigned_traces;
  for (const auto& trace : traces) {
    std::string worker_id = assigner_->GetWorkerForTrace(trace);
    assigned_traces[worker_id].emplace_back(trace);
  }
  std::vector<base::Future<base::Status>> futures;
  for (auto it = worker_sessions_.GetIterator(); it; ++it) {
    futures.emplace_back(it.value()->SetTraces(assigned_traces[it.key()]));
  }
  return base::StreamFrom(std::move(futures))
      .Map([](base::Future<base::Status> resp) { return resp; })
      .Collect(base::AllOkCollector());
}

base::Stream<RpcResponse> ManagerSessionImpl::TraceProcessorRpc(
    const uint8_t* data,
    uint32_t size) {
  std::vector<base::Stream<RpcResponse>> streams;
  for (auto it = worker_sessions_.GetIterator(); it; ++it) {
    streams.emplace_back(it.value()->TraceProcessorRpc(data, size));
  }
  return base::FlattenStreams(std::move(streams));
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
