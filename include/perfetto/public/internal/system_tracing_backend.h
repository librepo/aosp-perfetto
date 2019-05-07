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

#ifndef INCLUDE_PERFETTO_PUBLIC_INTERNAL_SYSTEM_TRACING_BACKEND_H_
#define INCLUDE_PERFETTO_PUBLIC_INTERNAL_SYSTEM_TRACING_BACKEND_H_

#include <stddef.h>
#include <stdint.h>

#include "perfetto/base/thread_task_runner.h"
#include "perfetto/public/tracing.h"
#include "perfetto/tracing/core/producer.h"

namespace perfetto {
namespace internal {

class SystemTracingBackend : public TracingBackend {
 public:
  SystemTracingBackend();

  // TracingBackend implementation.
  std::unique_ptr<ProducerEndpoint> ConnectProducer(Producer*) override;

 private:
  SystemTracingBackend(const SystemTracingBackend&) = delete;
  SystemTracingBackend& operator=(const SystemTracingBackend&) = delete;

  base::ThreadTaskRunner thread_task_runner_;
};

}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_INTERNAL_SYSTEM_TRACING_BACKEND_H_
