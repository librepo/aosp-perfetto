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

#include "src/cloud_trace_processor/worker_impl.h"

#include <memory>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/threading/future.h"
#include "perfetto/ext/base/threading/stream.h"
#include "perfetto/ext/base/uuid.h"
#include "perfetto/ext/cloud_trace_processor/worker.h"
#include "protos/perfetto/cloud_trace_processor/common.pb.h"
#include "protos/perfetto/cloud_trace_processor/orchestrator.pb.h"
#include "protos/perfetto/cloud_trace_processor/worker.pb.h"
#include "src/cloud_trace_processor/trace_processor_wrapper.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace cloud_trace_processor {

Worker::~Worker() = default;

std::unique_ptr<Worker> Worker::CreateInProcesss(CtpEnvironment* environment,
                                                 base::ThreadPool* pool) {
  return std::make_unique<WorkerImpl>(environment, pool);
}

WorkerImpl::WorkerImpl(CtpEnvironment* environment, base::ThreadPool* pool)
    : environment_(environment), thread_pool_(pool) {}

base::StatusOrStream<protos::SyncTraceStateResponse> WorkerImpl::SyncTraceState(
    const protos::SyncTraceStateArgs& args) {
  base::FlatHashMap<std::string, std::unique_ptr<Wrapper>> new_wrappers;
  std::vector<base::StatusStream> streams;
  for (const std::string& trace : args.traces()) {
    auto* ptr = wrappers_.Find(trace);
    if (ptr) {
      new_wrappers.Insert(trace, std::move(*ptr));
      continue;
    }
    auto tp = std::make_unique<TraceProcessorWrapper>(
        trace, thread_pool_, TraceProcessorWrapper::Statefulness::kStateless);
    auto load_trace_future = tp->LoadTrace(environment_->ReadFile(trace));
    new_wrappers.Insert(trace, std::move(tp));
    streams.emplace_back(base::StreamFromFuture(std::move(load_trace_future)));
  }
  wrappers_ = std::move(new_wrappers);
  return base::FlattenStreams(std::move(streams))
      .MapFuture([](base::Status status) {
        if (!status.ok()) {
          return base::StatusOrFuture<protos::SyncTraceStateResponse>(status);
        }
        return base::StatusOrFuture<protos::SyncTraceStateResponse>(
            protos::SyncTraceStateResponse());
      });
}

base::StatusOrStream<protos::QueryTraceResponse> WorkerImpl::QueryTrace(
    const protos::QueryTraceArgs& args) {
  auto* tp = wrappers_.Find(args.trace());
  if (!tp) {
    return base::StreamOf<base::StatusOr<protos::QueryTraceResponse>>(
        base::ErrStatus("%s: trace not found", args.trace().c_str()));
  }
  return tp->get()->Query(args.sql_query());
}

}  // namespace cloud_trace_processor
}  // namespace perfetto
