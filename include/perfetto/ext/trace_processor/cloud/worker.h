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

#include "perfetto/base/status.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/status_or.h"

namespace perfetto {
namespace protos {
namespace gen {

class GroupCreateArgs;
class GroupSetTracesArgs;
class GroupSetTracesResponse;
class GroupQueryArgs;
class GroupQueryResponse;

}  // namespace gen
}  // namespace protos
}  // namespace perfetto

namespace perfetto {
namespace trace_processor {
namespace cloud {

class TraceGroup;

class Worker {
 public:
  using GroupCreateArgs = protos::gen::GroupCreateArgs;

  virtual ~Worker();

  virtual base::Future<base::StatusOr<std::unique_ptr<TraceGroup>>>
  CreateTraceGroup(const GroupCreateArgs&) = 0;
};

class TraceGroup {
 public:
  using SetTracesArgs = protos::gen::GroupSetTracesArgs;
  using SetTracesResponse = protos::gen::GroupSetTracesResponse;
  using QueryArgs = protos::gen::GroupQueryArgs;
  using QueryResponse = protos::gen::GroupQueryResponse;

  virtual ~TraceGroup();

  virtual base::StatusOrStream<SetTracesResponse> SetTraces(
      const SetTracesArgs&) = 0;
  virtual base::StatusOrStream<QueryResponse> Query(const QueryArgs&) = 0;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_WORKER_H_
