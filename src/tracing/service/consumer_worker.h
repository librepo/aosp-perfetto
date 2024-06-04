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

#ifndef SRC_TRACING_SERVICE_CONSUMER_WORKER_H_
#define SRC_TRACING_SERVICE_CONSUMER_WORKER_H_

#include <map>
#include <memory>
#include <string>

#include "perfetto/ext/tracing/core/consumer.h"
#include "perfetto/ext/tracing/core/tracing_service.h"
#include "src/tracing/service/tracing_service_impl.h"

namespace perfetto {

namespace base {
class TaskRunner;
}  // namespace base

class ConsumerWorker {
 public:
  // The implementation behind the service endpoint exposed to each consumer.
  class ConsumerEndpointImpl : public TracingService::ConsumerEndpoint {
   public:
    ConsumerEndpointImpl(ConsumerWorker*,
                         base::TaskRunner*,
                         Consumer*,
                         uid_t uid);
    ~ConsumerEndpointImpl() override;

    void NotifyOnTracingDisabled(const std::string& error);
    // TracingService::ConsumerEndpoint implementation.
    void EnableTracing(const TraceConfig&, base::ScopedFile) override;
    void ChangeTraceConfig(const TraceConfig& cfg) override;
    void StartTracing() override;
    void DisableTracing() override;
    void ReadBuffers() override;
    void FreeBuffers() override;
    void Flush(uint32_t timeout_ms, FlushCallback, FlushFlags) override;
    void Detach(const std::string& key) override;
    void Attach(const std::string& key) override;
    void GetTraceStats() override;
    void ObserveEvents(uint32_t enabled_event_types) override;
    void QueryServiceState(QueryServiceStateArgs,
                           QueryServiceStateCallback) override;
    void QueryCapabilities(QueryCapabilitiesCallback) override;
    void SaveTraceForBugreport(SaveTraceForBugreportCallback) override;
    void CloneSession(TracingSessionID, CloneSessionArgs) override;

    base::WeakPtr<ConsumerEndpointImpl> GetWeakPtr() {
      return weak_ptr_factory_.GetWeakPtr();
    }
    void OnTraceData(std::vector<TracePacket>, bool has_more);
    void PostOnConnect();

   private:
    friend class TracingServiceImpl;
    friend class ConsumerWorker;
    ConsumerEndpointImpl(const ConsumerEndpointImpl&) = delete;
    ConsumerEndpointImpl& operator=(const ConsumerEndpointImpl&) = delete;

    base::TaskRunner* const task_runner_;
    ConsumerWorker* const consumer_worker_;
    Consumer* const consumer_;
    uid_t const uid_;
    TracingSessionID tracing_session_id_ = 0;

    // Whether the consumer is interested in DataSourceInstance state change
    // events.
    uint32_t XXX_observable_events_mask_ = 0;

    PERFETTO_THREAD_CHECKER(thread_checker_)
    TaskRunnerWrapper task_runnerw_;  // XXX There should not be both this and
                                      // weak_ptr_factory.
    base::WeakPtrFactory<ConsumerEndpointImpl> weak_ptr_factory_;  // Keep last.
  };

  explicit ConsumerWorker(base::TaskRunner* task_runner,
                          TracingServiceImpl* service)
      : task_runnerw_(task_runner), service_(service) {}

  // Called by ConsumerEndpointImpl
  std::unique_ptr<TracingService::ConsumerEndpoint> ConnectConsumer(Consumer*,
                                                                    uid_t);
  void DisconnectConsumer(ConsumerEndpointImpl*);
  base::Status EnableTracing(ConsumerEndpointImpl*,
                             const TraceConfig&,
                             base::ScopedFile);
  void FreeBuffers(TracingSessionID tsid);
  bool DetachConsumer(ConsumerEndpointImpl*, std::string);
  bool AttachConsumer(ConsumerEndpointImpl*, std::string);
  base::Status FlushAndCloneSession(ConsumerEndpointImpl*,
                                    TracingSessionID tsid,
                                    bool skip_trace_filter,
                                    bool for_bugreport);
  bool GetStats(TracingSessionID);
  void ChangeTraceConfig(TracingSessionID tsid, const TraceConfig& updated_cfg);
  void StartTracing(TracingSessionID);
  void DisableTracing(TracingSessionID);
  void ObserveEvents(TracingSessionID, uint32_t events_mask);
  void Flush(TracingSessionID,
             uint32_t timeout_ms,
             ConsumerEndpoint::FlushCallback,
             FlushFlags);
  void ReadBuffersIntoConsumer(TracingSessionID);
  void QueryServiceState(ConsumerEndpoint::QueryServiceStateArgs args,
                         ConsumerEndpoint::QueryServiceStateCallback callback);

  // Called by TracingServiceImpl
  void ErrorEnablingTracing(TracingSessionID tsid, std::string);
  void CloneDone(TracingSessionID tsid, const Consumer::OnSessionClonedArgs&);
  void OnObservableEvents(TracingSessionID tsid, ObservableEvents);
  void NotifyOnTracingDisabled(TracingSessionID tsid, const std::string& error);
  void StartReadBufferIntoFile(TracingSessionID tsid);
  void DoneReadBuffer(TracingSessionID,
                      bool success,
                      std::vector<TracePacket>,
                      bool has_more);
  void FinalWrite(TracingSessionID);
  void TellMeFreeBuffers(TracingSessionID);
  void OnReadBuffersIntoConsumer(TracingSessionID,
                                 bool success,
                                 std::vector<TracePacket>,
                                 bool has_more);
  void DoneQueryServiceState(TracingServiceState svc_state,
                             ConsumerEndpoint::QueryServiceStateCallback);
  void OnAttach(TracingSessionID, bool, TraceConfig);
  void OnTraceStats(TracingSessionID, bool, TraceStats);
  void SetMinWritePeriodMsForTesting(uint32_t val);

 private:
  struct TracingSessionData {
    uid_t uid;

    base::WeakPtr<ConsumerEndpointImpl> weak_consumer;

    // If the consumer detached the session, this variable defines the key used
    // for identifying the session later when reattaching.
    std::string detach_key;

    // This is set when the Consumer calls sets |write_into_file| == true in the
    // TraceConfig. In this case this represents the file we should stream the
    // trace packets into, rather than returning it to the consumer via
    // OnTraceData().
    base::ScopedFile write_into_file;
    uint32_t write_period_ms = 0;
    uint64_t max_file_size_bytes = 0;
    uint64_t bytes_written_into_file = 0;

    uint32_t delay_to_next_write_period_ms() const {
      PERFETTO_DCHECK(write_period_ms > 0);
      return write_period_ms -
             static_cast<uint32_t>(base::GetWallTimeMs().count() %
                                   write_period_ms);
    }
    bool final_write = false;
  };

  void ReadBuffersIntoFile(TracingSessionID tsid);
  bool WriteIntoFile(TracingSessionData*, std::vector<TracePacket>);

  // Returns the TracingSessionID matching the given uid and detach key, or
  // std::nullopt if no such session exists.
  std::optional<TracingSessionID> GetDetachedSession(uid_t uid,
                                                     const std::string& key);

  TracingSessionData* GetTracingSessionData(TracingSessionID);

  std::map<TracingSessionID, TracingSessionData> tracing_sessions_;
  TracingSessionID last_tracing_session_id_ = 0;

  std::map<std::string, int64_t> session_to_last_trace_s_;

  uint32_t min_write_period_ms_ = 100;  // Overridable for testing.

  TaskRunnerWrapper task_runnerw_;
  TracingServiceImpl* const service_;
};

}  // namespace perfetto

#endif  // SRC_TRACING_SERVICE_CONSUMER_WORKER_H_
