/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include "src/tracing/service/data_source_instance.h"

#include "perfetto/base/logging.h"
#include "src/tracing/service/async_consumer.h"
#include "src/tracing/service/async_producer.h"
#include "src/tracing/service/async_tracing_session.h"

namespace perfetto {

DataSourceInstance::DataSourceInstance(
    Attrs attrs,
    const TraceConfig::ProducerConfig& producer_cfg,
    base::TaskRunner* task_runner,
    base::AsyncHandle<AsyncTracingSession> session,
    base::AsyncHandle<AsyncProducer> producer,
    base::AsyncHandle<AsyncConsumer> consumer)
    : attrs_(std::move(attrs)),
      task_runner_(task_runner),
      session_(std::move(session)),
      producer_(std::move(producer)),
      consumer_(std::move(consumer)) {
  // The TaskRunner passed must be the one for the current thread.
  PERFETTO_DCHECK(task_runner_->RunsTasksOnCurrentThread());

  producer_.Send(
      M_Prd_SetupDataSource(attrs_.id, attrs_.cfg, std::move(producer_cfg)));

  // New data source instance starts out in CONFIGURED state.
  MaybeNotifyStateChangeToConsumer();
}

DataSourceInstance::~DataSourceInstance() = default;

// The returned handle terminates when either:
// - The producer acks to the stop.
// - The stop request times out (or is immediate).
// - The producer terminates (because the IPC layer disconnects).

// See the comments in AsyncTracingSession::On(M_FileWriter_Teminated msg) to
// understand the required semantics of Stop()
base::Future<void> DataSourceInstance::Stop(StopMode mode) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  if (state_ == State::STOPPED) {
    // If the DS is already stopped, don't ask the producer to stop it again as
    // that might trigger some odd behaviour in the data source. Just pretend
    // the data source acked the stop again and return a handle that will
    // resolve immediately.
    base::Promise<void> promise;
    promise.Resolve();
    return promise.GetFuture();
  }

  // TODO what should we do if we are in the CONFIGURED state ?

  pending_stop_promises_.emplace_back();
  auto res_future = pending_stop_promises_.back().GetFuture();

  if (state_ == State::STOPPING) {
    // If we got in this state it means that we previously asked the DS to stop
    // gracefully (e.g. due to a tracing session timeout) but then, before the
    // DS acked, we have been asked to stop it immediately (e.g. because the
    // user pressed Ctrl+C on perfetto_cmd or the producer disconnected).
    // In either case, we don't want to ask a DS to stop again (that might
    // trigger bugs in the user code).
    // What we want to do here is pretending that the timeout expired now,
    // rather than in the future, and any promise returned before (Which is
    // still awaiting for the timeout to expire).
    if (mode == StopMode::kStopImmediately) {
      OnStopCompleted(false);
    }
    return res_future;
  }

  uint32_t timeout_ms = attrs_.stop_timeout_ms;
  if (mode == StopMode::kStopImmediately)
    timeout_ms = 0;

  state_ = State::STOPPING;

  // If timeout_ms == 0, AsyncProducer will ack straight away (% PostTask())
  // without waiting for an IPC roundtrip. AsyncProducer also deals with ACK
  // timeout (it needs to do it itself to avoid leaking ack AsyncHandle(s)).
  M_Prd_StopDataSource stop_msg(attrs_.id, timeout_ms);
  base::Future<void> stop_future = stop_msg.stop_acked.GetFuture();
  producer_.Send(std::move(stop_msg));

  // TODO we need thenSafe here.
  stop_future.Then([this](bool acked) mutable {
    // It is safe to capture `this` here because ThenSafe() guarrantees that
    // the continuation is invoked only if session_ (who owns us) is alive.

    // This promise is resolved by AsyncProducer::On(M_Prd_StopDataSource), or
    // by the AsyncProducer dtor if it goes away due to a disconnect.
    OnStopCompleted(acked);
  });
  return res_future;
}

void DataSourceInstance::OnStopCompleted(bool acked) {
  PERFETTO_DCHECK_THREAD(thread_checker_);

  if (state_ != State::STOPPING) {
    // The timeout arrived after we completed succesfully, ignore.
    return;
  }

  // TODO maybe this should be a LOG + TraceConfig.verbose_logging.
  if (!acked) {
    PERFETTO_DLOG(
        "Data source stop timed out. DS:\"%s\", producer:\"%s\", "
        "IID:%" PRIu64,
        attrs_.ds_name.c_str(), attrs_.producer_name.c_str(), attrs_.id);
  }
  state_ = State::STOPPED;
  MaybeNotifyStateChangeToConsumer();

  auto promise_list = std::move(pending_stop_promises_);
  while (!promise_list.empty()) {
    if (acked) {
      promise_list.front().Resolve();
    } else {
      promise_list.front().Reject();
    }
    promise_list.pop_front();
  }
}

// TODO verify that we send the same events vs old TracingServiceImpl.
void DataSourceInstance::MaybeNotifyStateChangeToConsumer() {
  if (!attrs_.notify_state_changes_to_consumer)
    return;

  M_Consumer_DataSourceInstanceStateChange msg{};
  switch (state_) {
    case State::STARTED:
      msg.state_change.set_state(
          ObservableEvents::DATA_SOURCE_INSTANCE_STATE_STARTED);
      break;
    case State::CONFIGURED:
    case State::STOPPED:
      msg.state_change.set_state(
          ObservableEvents::DATA_SOURCE_INSTANCE_STATE_STOPPED);
      break;
    case State::STARTING:
    case State::STOPPING:
    default:
      return;  // We don't send notification for intermediate sates.
  }
  msg.state_change.set_data_source_name(attrs_.ds_name);
  msg.state_change.set_producer_name(attrs_.producer_name);
  consumer_.Send(std::move(msg));
}

}  // namespace perfetto
