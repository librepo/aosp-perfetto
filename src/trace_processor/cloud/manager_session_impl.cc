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
#include "perfetto/ext/base/futures/stream.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

std::unique_ptr<Session> Session::CreateManagerInstance(
    std::vector<std::unique_ptr<Session>> worker_sessions) {
  return std::unique_ptr<Session>(
      new ManagerSessionImpl(std::move(worker_sessions)));
}

ManagerSessionImpl::ManagerSessionImpl(
    std::vector<std::unique_ptr<Session>> worker_sessions)
    : worker_sessions_(std::move(worker_sessions)) {}

base::Future<base::Status> ManagerSessionImpl::SetTraces(
    const std::vector<std::string>& traces) {
  if (!traces_.empty()) {
    return base::ErrStatus("Session already has already been initialized");
  }
  if (traces.empty()) {
    return base::ErrStatus("Session being initialized with zero traces");
  }
  traces_ = traces;

  // Just do round-robin assignment of traces to workers.
  uint32_t worker_idx = 0;
  std::vector<std::vector<std::string>> worker_to_traces;
  worker_to_traces.resize(worker_sessions_.size());
  for (const auto& trace : traces) {
    worker_to_traces[worker_idx].emplace_back(trace);
    worker_idx = (worker_idx + 1) % worker_sessions_.size();
  }

  std::vector<base::Stream<base::Status>> streams;
  for (uint32_t i = 0; i < worker_to_traces.size(); ++i) {
    streams.emplace_back(base::StreamFromFuture(
        worker_sessions_[i]->SetTraces(worker_to_traces[i])));
  }
  return base::FlattenStreams(std::move(streams))
      .Collect(base::AllOkCollector());
}

base::Stream<base::StatusOr<RpcResponse>> ManagerSessionImpl::TraceProcessorRpc(
    const uint8_t* data,
    uint32_t size) {
  std::vector<base::Stream<base::StatusOr<RpcResponse>>> streams;
  for (const auto& worker : worker_sessions_) {
    streams.emplace_back(worker->TraceProcessorRpc(data, size));
  }
  return base::FlattenStreams(std::move(streams));
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
