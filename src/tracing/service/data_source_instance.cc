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
#include "src/tracing/service/async_producer.h"
#include "src/tracing/service/async_consumer.h"
#include "src/tracing/service/async_tracing_session.h"

namespace perfetto {

DataSourceInstance::DataSourceInstance(
    Attrs attrs,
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
}

DataSourceInstance::~DataSourceInstance() = default;

// The returned handle terminates when either:
// - The producer acks to the stop.
// - The stop request times out (or is immediate).
// - The producer terminates (because the IPC layer disconnects).
// TODO I could introduce Promise and this could be base::Promise<void>.
base::AsyncHandle<M_DSI_Stop::Task> DataSourceInstance::Stop(StopMode mode) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  auto ret_handle = M_DSI_Stop::Task::CreateNew(task_runner_);
  if (state_ == State::STOPPED) {
    // If the DS is already stopped, don't ask the producer to stop it again as
    // that might trigger some odd behaviour in the data source. Just pretend
    // the data source acked the stop again and return a handle that will
    // resolve within a PostMessage roundtrip.
    ret_handle.Send(M_DSI_StopAck());
    return ret_handle;
  }

  // TODO think about what happens if we first do Stop(gracefully) then soon
  // after Stop(immediately) because of an unregister. Will the first promise
  // will be resolved?

  uint32_t timeout_ms = attrs_.stop_timeout_ms;
  if (mode == StopMode::kStopImmediately)
    timeout_ms = 0;

  // TODO should we send this message even if we were in the CONFIGURED state ?
  state_ = State::STOPPING;

  // If timeout_ms == 0, AsyncProducer will ack straight away (% PostTask())
  // without waiting for an IPC roundtrip. AsyncProducer also deals with ACK
  // timeout (it needs to do it itself to avoid leaking ack AsyncHandle(s)).
  using OptionalAck = base::OptionalMsg<M_Prd_StopDataSource_Ack>;
  producer_
      .SendWithReply(M_Prd_StopDataSource(attrs_.id, timeout_ms), task_runner_)
      .ThenSafe(session_, [this, ret_handle](OptionalAck ack) {
        // It is safe to capture `this` here because ThenSafe() guarrantees that
        // the continuation is invoked only if session_ (who owns us) is alive.
        PERFETTO_DCHECK_THREAD(thread_checker_);
        bool did_ack = ack.has_value();
        if (!did_ack) {
          // TODO maybe this should be a LOG + TraceConfig.verbose_logging.
          PERFETTO_DLOG(
              "Data source stop timed out. DS:\"%s\", producer:\"%s\", "
              "IID:%" PRIu64,
              attrs_.ds_name.c_str(), attrs_.producer_name.c_str(), attrs_.id);
        }
        state_ = State::STOPPED;
        MaybeNotifyStateChangeToConsumer();
        ret_handle.Send(M_DSI_StopAck());
      });
  return ret_handle;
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
