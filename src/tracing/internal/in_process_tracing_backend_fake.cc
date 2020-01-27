/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "src/tracing/internal/in_process_tracing_backend.h"

#include "perfetto/base/logging.h"

namespace perfetto {
namespace internal {

InProcessTracingBackend::InProcessTracingBackend() {}

// static
InProcessTracingBackend* InProcessTracingBackend::GetInstance() {
  PERFETTO_ELOG(
      "In-process tracing backend not supported by the current build "
      "configuration");
  return nullptr;
}

std::unique_ptr<ProducerEndpoint> InProcessTracingBackend::ConnectProducer(
    const ConnectProducerArgs&) {
  PERFETTO_CHECK(false);  // Not reached.
}

std::unique_ptr<ConsumerEndpoint> InProcessTracingBackend::ConnectConsumer(
    const ConnectConsumerArgs&) {
  PERFETTO_CHECK(false);  // Not reached.
}

}  // namespace internal
}  // namespace perfetto
