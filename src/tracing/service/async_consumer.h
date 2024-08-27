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

#ifndef SRC_TRACING_SERVICE_ASYNC_CONSUMER_H_
#define SRC_TRACING_SERVICE_ASYNC_CONSUMER_H_

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/async.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/ext/tracing/core/basic_types.h"
#include "perfetto/ext/tracing/core/tracing_service.h"
#include "perfetto/tracing/core/forward_decls.h"
#include "src/tracing/service/async_messages.h"

namespace perfetto {

class AsyncTracingSession;

struct AsyncConsumerAttrs : public base::AsyncTaskReadonlyAttrs {
  explicit AsyncConsumerAttrs(ClientIdentity _cli)
      : client_identity(std::move(_cli)) {}
  ~AsyncConsumerAttrs() override;

  const ClientIdentity client_identity;

  uid_t uid() const { return client_identity.uid(); }
};

// This class acts as a bridge between the async message-passing system that we
// use to model TracingServiceImpl and our IPC system.
// Ths is the moral equivalent of what TracingServiceImpl::ConsumerEndpointImpl
// used to be.
class AsyncConsumer : public TracingService::ConsumerEndpoint,
                      public base::AsyncTask<AsyncConsumer,
                                             M_SvcCns_Disconnected,
                                             AsyncConsumerAttrs> {
 public:
  AsyncConsumer(base::AsyncHandle<TracingServiceImplV2>, Consumer*, uid_t);

  // This is called by the IPC layer on disconnection, as it's the one that
  // owns the unique_ptr to keep us alive.
  ~AsyncConsumer() override;

  // Async message handlers.
  void On(M_Consumer_AllDataSourcesStarted);
  void On(M_Consumer_DataSourceInstanceStateChange);
  void On(M_Consumer_ReadBuffersData);
  void On(M_Consumer_TracingSessionCreated);

  // TracingService::ConsumerEndpoint implementation.
  void EnableTracing(const TraceConfig&, base::ScopedFile) override;
  void ChangeTraceConfig(const TraceConfig&) override;
  void StartTracing() override;
  void DisableTracing() override;
  void CloneSession(TracingSessionID, CloneSessionArgs) override;
  void Flush(uint32_t, FlushCallback, FlushFlags) override;

  void ReadBuffers() override;
  void FreeBuffers() override;
  void Detach(const std::string& key) override;
  void Attach(const std::string& key) override;
  void GetTraceStats() override;
  void ObserveEvents(uint32_t events_mask) override;
  void QueryServiceState(QueryServiceStateArgs,
                         QueryServiceStateCallback) override;
  void QueryCapabilities(QueryCapabilitiesCallback) override;
  void SaveTraceForBugreport(SaveTraceForBugreportCallback) override;

 private:
  AsyncConsumer(const AsyncConsumer&) = delete;
  AsyncConsumer& operator=(const AsyncConsumer&) = delete;
  void LogConsumerErr(const char* msg);

  base::AsyncHandle<TracingServiceImplV2> tracing_svc_;
  base::AsyncHandle<AsyncTracingSession> session_;
  bool session_created_ = false;

  Consumer* const consumer_ipc_;
  const uid_t uid_;

  PERFETTO_THREAD_CHECKER(thread_checker_)
};

}  // namespace perfetto

#endif  // SRC_TRACING_SERVICE_ASYNC_CONSUMER_H_
