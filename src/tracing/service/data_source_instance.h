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

#ifndef SRC_TRACING_SERVICE_DATA_SOURCE_INSTANCE_H_
#define SRC_TRACING_SERVICE_DATA_SOURCE_INSTANCE_H_

#include "perfetto/ext/base/async.h"
#include "perfetto/ext/base/promise.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/tracing/core/basic_types.h"
#include "perfetto/tracing/core/data_source_config.h"
#include "perfetto/tracing/core/forward_decls.h"
#include "src/tracing/service/async_messages.h"

namespace perfetto {

class AsyncProducer;
class AsyncTracingSession;

// Keeps track of the lifecycle of data source instances within a tracing
// session. This is used only by AsyncTracingService.
class DataSourceInstance {
 public:
  static constexpr uint32_t kDataSourceSartTimeoutMs = 5000;
  static constexpr uint32_t kDataSourceStopTimeoutMs = 5000;

  enum class State { CONFIGURED, STARTING, STARTED, STOPPING, STOPPED };

  // Configuration attrs that are defined when constructing and stay constant
  // throughout the lifecycle of the DSI.
  struct Attrs {
    DataSourceInstanceID id;
    std::string ds_name;
    std::string producer_name;  // TODO I know I will forget to fill these.
    DataSourceConfig cfg;

    // stop_timeout_ms == 0 means the DS doesn't support will_notify_on_stop.
    uint32_t stop_timeout_ms = kDataSourceStopTimeoutMs;

    // start_timeout_ms == 0 means the DS doesn't support will_notify_on_start.
    uint32_t start_timeout_ms = kDataSourceStopTimeoutMs;

    bool handles_incremental_state_invalidation = false;
    bool no_flush = false;

    // True if the consumer uses ObservableEvents::TYPE_DATA_SOURCES_INSTANCES.
    bool notify_state_changes_to_consumer = false;
  };

  // The TaskRunner passed must be the one for the current thread, that is, the
  // same TaskRunner where the AsyncTracingSession that owns us lives.
  DataSourceInstance(Attrs,
                     base::TaskRunner*,
                     base::AsyncHandle<AsyncTracingSession>,
                     base::AsyncHandle<AsyncProducer>,
                     base::AsyncHandle<AsyncConsumer>);
  ~DataSourceInstance();
  DataSourceInstance(const DataSourceInstance&) = delete;
  DataSourceInstance& operator=(const DataSourceInstance&) = delete;

  // Issues a stop to the the data source and returns a task that is resolved
  // when either the DS acks, or the timeout expires, whichever comes first.
  // If the data source is already stopped it resolves the task immediately.
  // timeout_ms = 0 means stop immediately.
  enum StopMode { kStopImmediately, kWaitForStopAckIfSupported };
  base::Future<void> Stop(StopMode);

  const Attrs& attrs() const { return attrs_; }
  State state() const { return state_; }

  const base::AsyncHandle<AsyncProducer>& producer() const { return producer_; }

 private:
  void MaybeNotifyStateChangeToConsumer();

  const Attrs attrs_;
  base::TaskRunner* const task_runner_;
  base::AsyncHandle<AsyncTracingSession> session_;  // For lifetime checks.
  base::AsyncHandle<AsyncProducer> producer_;       // For sending IPCs.
  base::AsyncHandle<AsyncConsumer> consumer_;  // For DSInstanceStateChange.
  State state_ = State::CONFIGURED;

  PERFETTO_THREAD_CHECKER(thread_checker_)
};

}  // namespace perfetto

#endif  // SRC_TRACING_SERVICE_DATA_SOURCE_INSTANCE_H_
