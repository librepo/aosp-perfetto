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

#include "src/trace_processor/cloud/trace_processor_wrapper.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/threading/future.h"
#include "perfetto/ext/base/threading/poll.h"
#include "perfetto/ext/base/threading/stream.h"
#include "perfetto/ext/base/threading/thread_pool.h"
#include "perfetto/ext/base/threading/util.h"
#include "perfetto/protozero/proto_utils.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "perfetto/trace_processor/trace_processor.h"
#include "protos/perfetto/trace_processor/cloud_trace_processor.pb.h"
#include "src/protozero/proto_ring_buffer.h"
#include "src/trace_processor/rpc/query_result_serializer.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

TraceProcessorWrapper::TraceProcessorWrapper(std::string trace_path,
                                             base::ThreadPool* thread_pool,
                                             Statefulness statefulness)
    : shared_state_(new SharedState()) {
  shared_state_->trace_path = trace_path;
  shared_state_->thread_pool = thread_pool;
  shared_state_->statefulness = statefulness;

  Config config;
  config.ingest_ftrace_in_raw_table = false;
  shared_state_->trace_processor = TraceProcessor::CreateInstance(config);
}

TraceProcessorWrapper::~TraceProcessorWrapper() {
  PERFETTO_CHECK(!is_request_active_);
  PERFETTO_CHECK(!shared_state_->trace_processor_busy.load());
}

base::Future<base::Status> TraceProcessorWrapper::LoadTrace(
    base::Stream<base::StatusOr<std::string>> file_stream) {
  if (is_request_active_) {
    return base::ErrStatus("Request is already in flight");
  }
  if (shared_state_->trace_processor_busy.load()) {
    return base::ErrStatus("Trace processor busy");
  }
  is_request_active_ = true;
  return std::move(file_stream)
      .Map([this](base::StatusOr<std::string> d) -> base::Future<base::Status> {
        PERFETTO_ELOG("LoadTrace: Data Map");
        RETURN_IF_ERROR(d.status());
        return base::RunOnceOnThreadPool<base::Status>(
            shared_state_->thread_pool,
            [res = std::move(*d), ss = shared_state_] {
              return ss->trace_processor->Parse(
                  TraceBlobView(TraceBlob::CopyFrom(res.data(), res.size())));
            });
      })
      .Collect(base::AllOkCollector())
      .ContinueWith([this](base::Status status) -> base::Future<base::Status> {
        PERFETTO_ELOG("LoadTrace: Result");
        RETURN_IF_ERROR(status);
        return base::RunOnceOnThreadPool<base::Status>(
            shared_state_->thread_pool, [ss = shared_state_] {
              ss->trace_processor->NotifyEndOfFile();
              return base::OkStatus();
            });
      })
      .ContinueWith([this](base::Status status) -> base::Future<base::Status> {
        is_request_active_ = false;
        return status;
      });
}

base::Stream<base::StatusOr<protos::GroupQueryResponse>>
TraceProcessorWrapper::Query(const std::string& query) {
  using StatusOrResponse = base::StatusOr<protos::GroupQueryResponse>;
  if (is_request_active_) {
    return base::StreamOf<StatusOrResponse>(
        base::ErrStatus("Request is already in flight"));
  }
  if (shared_state_->trace_processor_busy.load()) {
    return base::StreamOf<StatusOrResponse>(
        base::ErrStatus("Trace processor busy"));
  }
  is_request_active_ = true;
  std::shared_ptr<QueryState> state(
      new QueryState{shared_state_, nullptr, std::vector<uint8_t>(), true});
  return base::RunOnThreadPool<StatusOrResponse>(
             state->shared_state->thread_pool,
             [state, query]() -> base::Optional<protos::GroupQueryResponse> {
               if (!state->serializer) {
                 auto it =
                     state->shared_state->trace_processor->ExecuteQuery(query);
                 state->serializer.reset(
                     new QueryResultSerializer(std::move(it)));
               }
               if (!state->has_more) {
                 if (state->shared_state->statefulness ==
                     Statefulness::kStateless) {
                   state->shared_state->trace_processor->RestoreInitialTables();
                 }
                 return base::nullopt;
               }
               protos::GroupQueryResponse resp;
               *resp.mutable_trace() = state->shared_state->trace_path;

               PERFETTO_ELOG("Serialize");
               state->has_more = state->serializer->Serialize(&state->result);
               auto* res_proto = resp.mutable_result();
               res_proto->ParseFromArray(
                   state->result.data(),
                   static_cast<int>(state->result.size()));
               state->result.clear();
               return resp;
             })
      .Concat(base::OnDestroyStream<StatusOrResponse>(
          [this]() { is_request_active_ = false; }));
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
