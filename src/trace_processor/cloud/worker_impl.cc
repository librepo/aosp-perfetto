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

#include "perfetto/base/status.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/uuid.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "protos/perfetto/trace_processor/cloud_trace_processor.pb.h"
#include "src/trace_processor/cloud/trace_processor_wrapper.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

Worker::~Worker() = default;

std::unique_ptr<Worker> Worker::CreateInstance(Environment* environment,
                                               base::ThreadPool* pool) {
  return std::make_unique<WorkerImpl>(environment, pool);
}

WorkerImpl::WorkerImpl(Environment* environment, base::ThreadPool* pool)
    : environment_(environment), thread_pool_(pool) {}

base::StatusOrFuture<protos::GroupCreateResponse> WorkerImpl::TraceGroupCreate(
    const protos::GroupCreateArgs& args) {
  PERFETTO_CHECK(args.group_type() == protos::GroupType::STATELESS);
  base::Uuid uuid = base::Uuidv4();
  auto it_and_inserted = groups_.Insert(uuid.ToPrettyString(), TraceGroup());
  PERFETTO_CHECK(it_and_inserted.second);

  protos::GroupCreateResponse resp;
  *resp.mutable_id() = uuid.ToPrettyString();
  return base::StatusOr<protos::GroupCreateResponse>(resp);
}

base::StatusOrStream<protos::GroupSetTracesResponse>
WorkerImpl::TraceGroupSetTraces(const protos::GroupSetTracesArgs& args) {
  TraceGroup* group = groups_.Find(args.id());
  if (!group) {
    return base::StreamOf(base::StatusOr<protos::GroupSetTracesResponse>(
        base::ErrStatus("Unable to find group %s", args.id().c_str())));
  }

  std::vector<base::StatusOrStream<protos::GroupSetTracesResponse>> streams;
  for (const std::string& trace : args.traces()) {
    auto file = environment_->ReadFile(trace);
    if (!file.ok()) {
      return base::StreamOf(
          base::StatusOr<protos::GroupSetTracesResponse>(file.status()));
    }
    auto tp = std::make_unique<TraceProcessorWrapper>(
        trace, thread_pool_, TraceProcessorWrapper::Statefulness::kStateless);
    auto fut = tp->LoadTrace(std::move(file.value()))
                   .ContinueWith(
                       [trace](base::Status status)
                           -> base::StatusOr<protos::GroupSetTracesResponse> {
                         RETURN_IF_ERROR(status);
                         protos::GroupSetTracesResponse resp;
                         *resp.mutable_trace() = trace;
                         return resp;
                       });
    group->tps.emplace_back(std::move(tp));
    streams.emplace_back(base::StreamFromFuture(std::move(fut)));
  }
  return base::FlattenStreams(std::move(streams));
}

base::StatusOrStream<protos::GroupQueryResponse> WorkerImpl::TraceGroupQuery(
    const protos::GroupQueryArgs& args) {
  TraceGroup* group = groups_.Find(args.id());
  if (!group) {
    return base::StreamOf(base::StatusOr<protos::GroupQueryResponse>(
        base::ErrStatus("Unable to find group %s", args.id().c_str())));
  }
  std::vector<base::StatusOrStream<protos::GroupQueryResponse>> streams;
  streams.reserve(group->tps.size());
  for (std::unique_ptr<TraceProcessorWrapper>& tp : group->tps) {
    streams.emplace_back(tp->Query(args.sql_query()));
  }
  return base::FlattenStreams(std::move(streams));
}

base::StatusOrFuture<protos::GroupDestroyResponse>
WorkerImpl::TraceGroupDestroy(const protos::GroupDestroyArgs& args) {
  if (!groups_.Erase(args.id())) {
    return base::StatusOr<protos::GroupDestroyResponse>(
        base::ErrStatus("Unable to find group %s", args.id().c_str()));
  }
  return base::StatusOr<protos::GroupDestroyResponse>(
      protos::GroupDestroyResponse());
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
