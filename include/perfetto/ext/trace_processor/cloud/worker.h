/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_WORKER_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_WORKER_H_

#include <memory>
#include <vector>

#include "perfetto/ext/base/threading/future.h"
#include "perfetto/ext/base/threading/stream.h"
#include "protos/perfetto/trace_processor/cloud_trace_processor.pb.h"

namespace perfetto {
namespace base {

class ThreadPool;

}

namespace protos {

class GroupCreateArgs;
class GroupCreateResponse;

class GroupSetTracesArgs;
class GroupSetTracesResponse;

class GroupQueryArgs;
class GroupQueryResponse;

}  // namespace protos
}  // namespace perfetto

namespace perfetto {
namespace trace_processor {
namespace cloud {

class TraceGroup;
class Environment;

class Worker {
 public:
  virtual ~Worker();

  static std::unique_ptr<Worker> CreateInstance(Environment*,
                                                base::ThreadPool*);

  virtual base::StatusOrFuture<protos::GroupCreateResponse> TraceGroupCreate(
      const protos::GroupCreateArgs&) = 0;
  virtual base::StatusOrStream<protos::GroupSetTracesResponse>
  TraceGroupSetTraces(const protos::GroupSetTracesArgs&) = 0;
  virtual base::StatusOrStream<protos::GroupQueryResponse> TraceGroupQuery(
      const protos::GroupQueryArgs&) = 0;
  virtual base::StatusOrFuture<protos::GroupDestroyResponse> TraceGroupDestroy(
      const protos::GroupDestroyArgs&) = 0;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_WORKER_H_
