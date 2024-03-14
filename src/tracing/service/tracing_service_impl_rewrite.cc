/*
 * Copyright (C) 2017 The Android Open Source Project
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

#include "src/tracing/service/tracing_service_impl.h"

#include <limits.h>
#include <string.h>

#include <algorithm>
#include <cinttypes>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <variant>
#include <vector>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/tracing/core/basic_types.h"
#include "perfetto/ext/tracing/core/producer.h"
#include "src/tracing/service/tracing_service_async_flush.h"
#include "src/tracing/service/tracing_service_async_tracing_session.h"


namespace perfetto {

// -----------------------------------------------------------------------------
// tracing_service/producer_endpoint.h
// -----------------------------------------------------------------------------

class FlushTask;

struct Producer_Flush : public AsyncMessage {
  FlushRequestID flush_id;
  FlushFlags flush_flags;
  AsyncHandle<FlushTask> flush_task;  // The FlushTask to send replies to.
  std::vector<DataSourceInstanceID> data_sources;
};

using Producer_Messages = std::variant<Producer_Flush>;
using Producer_Result = AsyncNoResult;

class ProducerEndp : public AsyncTask<Producer_Messages, Producer_Result>
/*,public TracingService::ProducerEndpoint*/ {
 private:
  void On(Producer_Flush args) {
    outstanding_flushes_.emplace(args.flush_id, args.flush_task);
    producer_->Flush(args.flush_id, args.data_sources.data(),
                     args.data_sources.size(), args.flush_flags);
  }

  void NotifyFlushComplete(FlushRequestID id) {
    auto it = outstanding_flushes_.find(id);
    if (it == outstanding_flushes_.end()) {
      // The producer is buggy or misbehaving.
      return;
    }
    AsyncHandle<FlushTask> flush_task = std::move(it->second);
    outstanding_flushes_.erase(it);
    Flush_NotifyDoneForProducer args;
    args.flush_request_id = id;
    args.producer = AsyncHandle<Producer>(this);  // TODO figure this out
    flush_task.Send(std::move(args));
  }

  std::map<FlushRequestID, AsyncHandle<FlushTask>> outstanding_flushes_;

  // The generic interface from include/tracing/core/.
  // This is effectively a ProducerIpcService::RemoteProducer
  Producer* producer_;
};

// -----------------------------------------------------------------------------
// tracing_service/tracing_session.h
// -----------------------------------------------------------------------------

class FlushTask;

struct TS_ScrapeSharemdMemoryBuffers : public AsyncMessage {};

struct TS_Flush : public AsyncMessage {
  uint32_t timeout_ms = 0;
  FlushFlags flush_flags;
  AsyncHandle<FlushTask> handle;  // It's empty and gets bound.
};

using TS_Messages = std::variant<TS_ScrapeSharemdMemoryBuffers,  //
                                 TS_Flush                        //
                                 >;

struct TS_Result : public AsyncResult {
  explicit TS_Result(bool s) : success(s) {}
  bool success = false;
};

class TracingSession : public AsyncTask<TS_Messages, TS_Result> {
 public:
  // Pretty much all TODO here.
 private:
  void On(TS_ScrapeSharemdMemoryBuffers) {}

  void On(TS_Flush args) {
    uint32_t timeout_ms = args.timeout_ms;
    if (!timeout_ms)
      timeout_ms = this->flush_timeout_ms();

    if (pending_flushes_.size() > 1000) {
      PERFETTO_ELOG("Too many flushes (%zu) pending for the tracing session",
                    pending_flushes_.size());
      return AsyncTask::Terminate(TS_Result(false));
    }

    if (state_ != TracingSession::STARTED) {
      PERFETTO_LOG("Flush() called, but tracing has not been started");
      return AsyncTask::Terminate(TS_Result(false));
    }

    ++flushes_requested_;

    // TODO: this needs to be global, not TracingSession scoped.
    FlushRequestID flush_request_id = ++last_flush_request_id_;
    Flush_Start flush_start;
    flush_start.flush_id = flush_request_id;
    flush_start.timeout_ms = timeout_ms;
    flush_start.data_source_instances = data_source_instances_;

    AsyncHandle<FlushTask> flush_task;  // TODO create here
    flush_task.Send(std::move(flush_start));

    // TODO I feel that Join should take an adapter to turn the result
    // into a message that we can handle with On().
    // flush_task.Join(this::On(Flush_Result)) TODO

    auto& pending_flush =
        pending_flushes_.emplace_hint(pending_flushes_.end(), flush_request_id,
                                      PendingFlush(std::move(flush_task)));
  }

  void On(Flush_Result args) {
    // TODO
    // for (auto& producer_id_and_producer : producers_) {
    //      ScrapeSharedMemoryBuffers(tracing_session,
    //      producer_id_and_producer.second);
    //}
    // SnapshotLifecyleEvent(
    //     tracing_session,
    //     protos::pbzero::TracingServiceEvent::kAllDataSourcesFlushedFieldNumber,
    //     true /* snapshot_clocks */);
    flushes_succeeded_ += args.success ? 1 : 0;
    flushes_failed_ += args.success ? 0 : 1;
    // TODO ack the flush to the caller. figure out chaining here.
  }

  // Data source instances involved in this session.
  std::map<AsyncHandle<Producer>, std::vector<DataSourceInstanceID>>
      data_source_instances_;

  std::map<FlushRequestID, AsyncHandle<FlushTask>> pending_flushes_;

  // TODO this needs to be global somehow.
  FlushRequestID last_flush_request_id_ = 0;

  // stats
  uint32_t flushes_requested_ = 0;
  uint32_t flushes_succeeded_ = 0;
  uint32_t flushes_failed_ = 0;
};

// -----------------------------------------------------------------------------
// tracing_service/flush.h
// -----------------------------------------------------------------------------
struct Flush_Start : public AsyncMessage {
  FlushRequestID flush_id;
  uint32_t timeout_ms;
  std::map<AsyncHandle<Producer>, std::vector<DataSourceInstanceID>>
      data_source_instances;
};

struct Flush_NotifyDoneForProducer : public AsyncMessage {
  AsyncHandle<Producer> producer;
  FlushRequestID flush_request_id;
};

struct Flush_Timeout : public AsyncMessage {};

struct Flush_Result : public AsyncResult {
  explicit Flush_Result(bool s) : success(s) {}
  bool success;
};

using Flush_Messages = std::variant<  //
    Flush_Start,                      //
    Flush_NotifyDoneForProducer,      //
    Flush_Timeout                     //
    >;

class FlushTask : public AsyncTaskBase {
 public:
  using AsyncMessages = Flush_Messages;
  using AsyncResult = Flush_Result;

 private:
  void On(Flush_Start args) {
    for (auto& [producer, data_source_instances] : args.data_source_instances) {
      Producer_Flush pr_args;
      pr_args.data_sources = std::move(data_source_instances);
      pr_args.flush_task = AsyncHandle<FlushTask>(this);  // TODO figure out.
      pr_args.flush_flags = args.flush_flags;
      pr_args.flush_id = args.flush_id;
      producer.Send(std::move(pr_args));
      pending_producers_.emplace(std::move(producer));
    }
  }

  void On(Flush_Timeout) {
    AsyncTask::Terminate(Flush_Result(false));  //
  }

  void On(Flush_NotifyDoneForProducer args) {
    pending_producers_.erase(args.producer);
    if (!pending_producers_.empty())
      return;

    // All producers acked.
    AsyncTask::Terminate(Flush_Result(true));
  }

 private:
  AsyncHandle<TracingSession> tracing_session_;
  std::set<AsyncHandle<Producer>> pending_producers_;
};

}  // namespace perfetto

int main() {
  return 0;
}
