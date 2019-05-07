/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "perfetto/public/internal/system_tracing_backend.h"

#include "perfetto/base/logging.h"
#include "perfetto/tracing/core/tracing_service.h"
#include "perfetto/tracing/ipc/producer_ipc_client.h"
#include "src/tracing/ipc/default_socket.h"

namespace perfetto {
namespace internal {

SystemTracingBackend::SystemTracingBackend()
    : thread_task_runner_(base::ThreadTaskRunner::CreateAndStart()) {}

std::unique_ptr<ProducerEndpoint> SystemTracingBackend::ConnectProducer(
    Producer* producer) {
  auto endpoint = ProducerIPCClient::Connect(GetProducerSocket(), producer,
                                             "TODO read proc cmdline",
                                             thread_task_runner_.get());
  PERFETTO_CHECK(endpoint);  // TODO think what to do here.
  return endpoint;
}

// base::TaskRunner* SystemTracingBackend::GetServiceTaskRunner() {
//   return thread_task_runner_.get();
// }

}  // namespace internal
}  // namespace perfetto
