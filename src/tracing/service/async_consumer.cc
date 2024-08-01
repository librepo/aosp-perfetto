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

#include "src/tracing/service/async_consumer.h"

#include "perfetto/base/logging.h"
#include "perfetto/ext/tracing/core/consumer.h"
#include "src/tracing/service/tracing_service_impl_v2.h"

namespace perfetto {

AsyncConsumer::AsyncConsumer(
    base::AsyncHandle<TracingServiceImplV2> tracing_svc,
    Consumer* consumer,
    uid_t uid)
    : tracing_svc_(tracing_svc),
      consumer_ipc_(consumer),
      uid_(uid),
      weak_ptr_factory_(this) {
  task_runner()->PostTask([weak_ptr = weak_ptr_factory_.GetWeakPtr()] {
    if (weak_ptr)
      weak_ptr->consumer_ipc_->OnConnect();
  });
}

// This is called by the IPC layer on disconnection. The IPC layer owns the
// unique_ptr that keep this class alive and is destroyed when a socket
// disconnection is detected (graceful or ungraceful).
AsyncConsumer::~AsyncConsumer() {
  // This sends a M_SvcPrd_Disconnected to the `tracing_svc_`.
  Terminate(M_SvcCns_Disconnected(GetHandleToSelf()));
  consumer_ipc_->OnDisconnect();
}

void AsyncConsumer::QueryServiceState(QueryServiceStateArgs args,
                                      QueryServiceStateCallback cb) {
  M_SvcCns_QueryServiceState qss_msg(std::move(args), uid_);
  tracing_svc_.SendWithReply(std::move(qss_msg), task_runner())
      .Then([cb](base::OptionalMsg<M_SvcCns_QueryServiceState_Reply> reply) {
        if (!reply.has_value()) {
          cb(false, TracingServiceState());
        } else {
          cb(true, reply->service_state);
        }
      });
}

void AsyncConsumer::On(M_Consumer_AllDataSourcesStarted) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::On(M_Consumer_DataSourceInstanceStateChange) {
  PERFETTO_FATAL("Not implemented");
}

void AsyncConsumer::EnableTracing(const TraceConfig&, base::ScopedFile) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::ChangeTraceConfig(const TraceConfig&) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::StartTracing() {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::DisableTracing() {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::CloneSession(TracingSessionID, CloneSessionArgs) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::Flush(uint32_t, FlushCallback, FlushFlags) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::ReadBuffers() {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::FreeBuffers() {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::Detach(const std::string&) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::Attach(const std::string&) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::GetTraceStats() {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::ObserveEvents(uint32_t) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::QueryCapabilities(QueryCapabilitiesCallback) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncConsumer::SaveTraceForBugreport(SaveTraceForBugreportCallback) {
  PERFETTO_FATAL("Not implemented");
}

}  // namespace perfetto
