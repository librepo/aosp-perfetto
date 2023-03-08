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
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/threading/future.h"
#include "perfetto/ext/base/threading/stream.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "protos/perfetto/trace_processor/cloud_trace_processor.pb.h"
#include "protos/perfetto/trace_processor/trace_processor.pb.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {
namespace {

base::Future<base::Status> SetTracesResponseToStatus(
    base::StatusOr<protos::GroupSetTracesResponse> response_or) {
  return response_or.status();
}

base::Future<base::StatusOr<protos::TracePoolQueryResponse>>
RpcResponseToPoolResponse(base::StatusOr<protos::GroupQueryResponse> resp) {
  PERFETTO_ELOG("RpcResponseToPoolResponse");
  RETURN_IF_ERROR(resp.status());
  protos::TracePoolQueryResponse ret;
  ret.set_trace(std::move(resp->trace()));
  *ret.mutable_result() = std::move(*resp->mutable_result());
  return ret;
}

base::StatusOrStream<protos::GroupSetTracesResponse> RoundRobinSetTraces(
    const std::vector<std::unique_ptr<Worker>>& workers,
    const std::vector<std::string>& group_ids,
    const std::vector<std::string>& traces) {
  PERFETTO_DCHECK(workers.size() == group_ids.size());

  uint32_t worker_idx = 0;
  std::vector<protos::GroupSetTracesArgs> protos;
  protos.resize(workers.size());
  for (uint32_t i = 0; i < workers.size(); ++i) {
    *protos[i].mutable_id() = group_ids[i];
  }
  for (const auto& trace : traces) {
    protos[worker_idx].add_traces(trace);
    worker_idx = (worker_idx + 1) % workers.size();
  }

  std::vector<base::StatusOrStream<protos::GroupSetTracesResponse>> streams;
  for (uint32_t i = 0; i < protos.size(); ++i) {
    streams.emplace_back(workers[i]->TraceGroupSetTraces(protos[i]));
  }
  return base::FlattenStreams(std::move(streams));
}
}  // namespace

Manager::~Manager() = default;

std::unique_ptr<Manager> Manager::CreateInstance(
    std::vector<std::unique_ptr<Worker>> workers) {
  return std::unique_ptr<Manager>(new ManagerImpl(std::move(workers)));
}

ManagerImpl::ManagerImpl(std::vector<std::unique_ptr<Worker>> workers)
    : workers_(std::move(workers)) {}

base::StatusOrFuture<protos::TracePoolCreateResponse>
ManagerImpl::TracePoolCreate(const protos::TracePoolCreateArgs& args) {
  if (!args.has_long_lived()) {
    return base::StatusOr<protos::TracePoolCreateResponse>(
        base::ErrStatus("Only long lived pools supported"));
  }

  std::string id = args.long_lived().id();
  TracePool* exist = pools_.Find(id);
  if (exist) {
    return base::StatusOr<protos::TracePoolCreateResponse>(
        base::ErrStatus("Pool %s already exists", id.c_str()));
  }
  protos::GroupCreateArgs group_args;
  group_args.set_group_type(protos::GroupType::STATELESS);
  return CreateGroupsFuture(group_args)
      .ContinueWith(
          [this, id](base::StatusOr<TracePool> pool)
              -> base::StatusOrFuture<protos::TracePoolCreateResponse> {
            RETURN_IF_ERROR(pool.status());
            auto it_and_inserted = pools_.Insert(id, std::move(pool.value()));
            if (!it_and_inserted.second) {
              return base::ErrStatus("Unable to insert pool %s", id.c_str());
            }
            return protos::TracePoolCreateResponse();
          });
}

base::StatusOrFuture<protos::TracePoolChangeTracesResponse>
ManagerImpl::TracePoolChangeTraces(
    const protos::TracePoolChangeTracesArgs& args) {
  std::string id = args.id();
  TracePool* pool = pools_.Find(id);
  if (!pool) {
    return base::StatusOr<protos::TracePoolChangeTracesResponse>(
        base::ErrStatus("Unable to find pool %s", id.c_str()));
  }
  if (!pool->loaded_traces.empty()) {
    return base::StatusOr<protos::TracePoolChangeTracesResponse>(
        base::ErrStatus(
            "Incrementally adding items to pool not currently supported"));
  }
  pool->loaded_traces.assign(args.traces_to_add().begin(),
                             args.traces_to_add().end());
  return RoundRobinSetTraces(workers_, pool->group_ids, pool->loaded_traces)
      .Map(&SetTracesResponseToStatus)
      .Collect(base::AllOkCollector())
      .ContinueWith(
          [](base::Status status)
              -> base::StatusOrFuture<protos::TracePoolChangeTracesResponse> {
            RETURN_IF_ERROR(status);
            return protos::TracePoolChangeTracesResponse();
          });
}

base::StatusOrStream<protos::TracePoolQueryResponse>
ManagerImpl::TracePoolQuery(const protos::TracePoolQueryArgs& args) {
  TracePool* pool = pools_.Find(args.selector().id());
  if (!pool) {
    return base::StreamOf(
        base::StatusOr<protos::TracePoolQueryResponse>(base::ErrStatus(
            "Unable to find pool %s", args.selector().id().c_str())));
  }
  std::vector<base::StatusOrStream<protos::GroupQueryResponse>> streams;
  for (uint32_t i = 0; i < workers_.size(); ++i) {
    protos::GroupQueryArgs group_args;
    *group_args.mutable_id() = pool->group_ids[i];
    *group_args.mutable_sql_query() = args.sql_query();
    streams.emplace_back(workers_[i]->TraceGroupQuery(group_args));
  }
  return base::FlattenStreams(std::move(streams))
      .Map(&RpcResponseToPoolResponse);
}

base::StatusOrFuture<protos::TracePoolDestroyResponse>
ManagerImpl::TracePoolDestroy(const protos::TracePoolDestroyArgs& args) {
  std::string id = args.id();
  TracePool* pool = pools_.Find(id);
  if (!pool) {
    return base::StatusOr<protos::TracePoolDestroyResponse>(
        base::ErrStatus("Unable to find pool %s", id.c_str()));
  }

  std::vector<base::StatusOrStream<protos::GroupDestroyResponse>> streams;
  for (uint32_t i = 0; i < workers_.size(); ++i) {
    protos::GroupDestroyArgs group_args;
    *group_args.mutable_id() = pool->group_ids[i];
    streams.emplace_back(
        base::StreamFromFuture(workers_[i]->TraceGroupDestroy(group_args)));
  }
  return base::FlattenStreams(std::move(streams))
      .Map([](base::StatusOr<protos::GroupDestroyResponse> resp)
               -> base::Future<base::Status> { return resp.status(); })
      .Collect(base::AllOkCollector())
      .ContinueWith(
          [this, id](base::Status status)
              -> base::StatusOrFuture<protos::TracePoolDestroyResponse> {
            RETURN_IF_ERROR(status);
            if (!pools_.Erase(id)) {
              return base::StatusOr<protos::TracePoolDestroyResponse>(
                  base::ErrStatus("Pool deletion race %s", id.c_str()));
            }
            return protos::TracePoolDestroyResponse();
          });
}

base::StatusOrFuture<ManagerImpl::TracePool> ManagerImpl::CreateGroupsFuture(
    const protos::GroupCreateArgs& args) {
  using IndexAndResponse = std::pair<uint32_t, protos::GroupCreateResponse>;
  std::vector<base::StatusOrStream<IndexAndResponse>> groups;
  for (uint32_t i = 0; i < workers_.size(); ++i) {
    auto future = workers_[i]->TraceGroupCreate(args).ContinueWith(
        [i](base::StatusOr<protos::GroupCreateResponse> resp)
            -> base::StatusOrFuture<IndexAndResponse> {
          RETURN_IF_ERROR(resp.status());
          return std::make_pair(i, std::move(resp.value()));
        });
    groups.emplace_back(base::StreamFromFuture(std::move(future)));
  }
  return base::FlattenStreams(std::move(groups))
      .Collect(base::StatusOrVectorCollector<IndexAndResponse>())
      .ContinueWith([](base::StatusOr<std::vector<IndexAndResponse>> resp)
                        -> base::StatusOrFuture<TracePool> {
        RETURN_IF_ERROR(resp.status());
        TracePool pool;
        pool.group_ids.resize(resp->size());
        for (uint32_t i = 0; i < resp->size(); ++i) {
          IndexAndResponse& idx_resp = resp.value()[i];
          pool.group_ids[idx_resp.first] = idx_resp.second.id();
        }
        return pool;
      });
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
