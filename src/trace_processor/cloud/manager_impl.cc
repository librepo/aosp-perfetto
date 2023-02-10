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
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "protos/perfetto/trace_processor/cloud_trace_processor.pb.h"
#include "protos/perfetto/trace_processor/trace_processor.pb.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {
namespace {

base::StatusOr<std::unique_ptr<TracePool>> CreatePool(
    base::StatusOr<std::vector<std::unique_ptr<TraceGroup>>> groups_or) {
  RETURN_IF_ERROR(groups_or.status());
  return std::unique_ptr<TracePool>(
      new TracePoolImpl(std::move(groups_or.value())));
}

base::StatusOr<std::unique_ptr<Session>> CreateSession(
    base::StatusOr<std::vector<std::unique_ptr<TraceGroup>>> groups_or) {
  RETURN_IF_ERROR(groups_or.status());
  return std::unique_ptr<Session>(
      new SessionImpl(std::move(groups_or.value())));
}

base::Status SetTracesResponseToStatus(
    base::StatusOr<TraceGroup::SetTracesResponse> response_or) {
  return response_or.status();
}

base::StatusOr<Session::LoadTracesResponse> SetTracesResponseToSessionResponse(
    base::StatusOr<TraceGroup::SetTracesResponse> response_or) {
  RETURN_IF_ERROR(response_or.status());
  Session::LoadTracesResponse resp;
  resp.set_trace(std::move(response_or->trace()));
  return resp;
}

base::StatusOr<TracePool::QueryResponse> RpcResponseToPoolResponse(
    base::StatusOr<TraceGroup::QueryResponse> resp) {
  RETURN_IF_ERROR(resp.status());
  TracePool::QueryResponse ret;
  ret.set_trace(std::move(resp->trace()));
  *ret.mutable_result() = std::move(*resp->mutable_result());
  return ret;
}

base::StatusOr<Session::QueryResponse> RpcResponseToSessionResponse(
    base::StatusOr<TraceGroup::QueryResponse> resp) {
  RETURN_IF_ERROR(resp.status());
  Session::QueryResponse ret;
  ret.set_trace(std::move(resp->trace()));
  *ret.mutable_result() = std::move(*resp->mutable_result());
  return ret;
}

base::StatusOrStream<TraceGroup::SetTracesResponse> RoundRobinSetTraces(
    const std::vector<std::unique_ptr<TraceGroup>>& groups,
    const std::vector<std::string>& traces) {
  uint32_t group_idx = 0;
  std::vector<std::vector<std::string>> groups_to_traces;
  groups_to_traces.resize(groups.size());
  for (const auto& trace : traces) {
    groups_to_traces[group_idx].emplace_back(trace);
    group_idx = (group_idx + 1) % groups.size();
  }

  std::vector<base::StatusOrStream<TraceGroup::SetTracesResponse>> streams;
  for (uint32_t i = 0; i < groups_to_traces.size(); ++i) {
    protos::GroupSetTracesArgs set_traces_args;
    set_traces_args.mutable_traces()->Assign(groups_to_traces[i].begin(),
                                             groups_to_traces[i].end());
    streams.emplace_back(groups[i]->SetTraces(set_traces_args));
  }
  return base::FlattenStreams(std::move(streams));
}
}  // namespace

////////////////////////////////////////////////////////////////////////////////
// ManagerImpl implementation
////////////////////////////////////////////////////////////////////////////////

base::StatusOrFuture<std::unique_ptr<TracePool>> ManagerImpl::NewTracePool() {
  protos::GroupCreateArgs args;
  args.set_group_type(protos::GroupType::STATELESS);
  return CreateGroupsFuture(args).ContinueWith(&CreatePool);
}

base::StatusOrFuture<std::unique_ptr<Session>> ManagerImpl::NewSession() {
  protos::GroupCreateArgs args;
  args.set_group_type(protos::GroupType::STATEFUL);
  return CreateGroupsFuture(args).ContinueWith(&CreateSession);
}

base::StatusOrFuture<std::vector<std::unique_ptr<TraceGroup>>>
ManagerImpl::CreateGroupsFuture(const protos::GroupCreateArgs& args) {
  std::vector<base::StatusOrStream<std::unique_ptr<TraceGroup>>> groups;
  for (auto& worker : workers_) {
    groups.emplace_back(base::StreamFromFuture(worker->CreateTraceGroup(args)));
  }
  return base::FlattenStreams(std::move(groups))
      .Collect(base::StatusOrVectorCollector<std::unique_ptr<TraceGroup>>());
}

////////////////////////////////////////////////////////////////////////////////
// TracePoolImpl implementation
////////////////////////////////////////////////////////////////////////////////

base::StatusFuture TracePoolImpl::ChangeTraces(const ChangeTracesArgs& args) {
  if (!args.traces_to_remove().empty()) {
    return base::ErrStatus("Removing items from pool not currently supported");
  }
  if (!loaded_traces_.empty()) {
    return base::ErrStatus(
        "Incrementally adding items to pool not currently supported");
  }
  loaded_traces_.assign(args.traces_to_add().begin(),
                        args.traces_to_add().end());
  return RoundRobinSetTraces(groups_, loaded_traces_)
      .Map(&SetTracesResponseToStatus)
      .Collect(base::AllOkCollector());
}

base::StatusOrStream<TracePool::QueryResponse> TracePoolImpl::Query(
    const QueryArgs& args) {
  TraceGroup::QueryArgs group_args;
  *group_args.mutable_args() = args.args();

  std::vector<base::StatusOrStream<TraceGroup::QueryResponse>> streams;
  for (const auto& group : groups_) {
    streams.emplace_back(group->Query(group_args));
  }
  return base::FlattenStreams(std::move(streams))
      .Map(&RpcResponseToPoolResponse);
}

////////////////////////////////////////////////////////////////////////////////
// SessionImpl implementation
////////////////////////////////////////////////////////////////////////////////

base::StatusOrStream<Session::LoadTracesResponse> SessionImpl::LoadTraces(
    const LoadTracesArgs& args) {
  if (!loaded_traces_.empty()) {
    return base::StreamOf<base::StatusOr<Session::LoadTracesResponse>>(
        base::ErrStatus(
            "Incrementally adding items to pool not currently supported"));
  }
  loaded_traces_.assign(args.traces().begin(), args.traces().end());
  return RoundRobinSetTraces(groups_, loaded_traces_)
      .Map(&SetTracesResponseToSessionResponse);
}

base::StatusOrStream<Session::QueryResponse> SessionImpl::Query(
    const QueryArgs& args) {
  TraceGroup::QueryArgs group_args;
  *group_args.mutable_args() = args.args();
  std::vector<base::StatusOrStream<TraceGroup::QueryResponse>> streams;
  for (const auto& group : groups_) {
    streams.emplace_back(group->Query(group_args));
  }
  return base::FlattenStreams(std::move(streams))
      .Map(&RpcResponseToSessionResponse);
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
