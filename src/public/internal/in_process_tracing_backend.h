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

#ifndef SRC_PUBLIC_INTERNAL_IN_PROCESS_TRACING_BACKEND_H_
#define SRC_PUBLIC_INTERNAL_IN_PROCESS_TRACING_BACKEND_H_

#include "perfetto/public/tracing.h"

namespace perfetto {

class Producer;
class TracingService;

namespace base {
class TaskRunner;
}

namespace internal {
class InProcessTracingBackend : public TracingBackend {
 public:
  static InProcessTracingBackend* GetInstance();

  // TracingBackend implementation.
  std::unique_ptr<ProducerEndpoint> ConnectProducer(
      Producer*,
      const std::string& producer_name,
      base::TaskRunner*) override;

  std::unique_ptr<ConsumerEndpoint> ConnectConsumer(Consumer*,
                                                    base::TaskRunner*) override;

 private:
  InProcessTracingBackend();
  TracingService* GetOrCreateService(base::TaskRunner*);

  std::unique_ptr<TracingService> service_;
};

}  // namespace internal
}  // namespace perfetto

#endif  // SRC_PUBLIC_INTERNAL_IN_PROCESS_TRACING_BACKEND_H_
