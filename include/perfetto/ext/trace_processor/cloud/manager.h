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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_MANAGER_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_MANAGER_H_

#include <memory>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/threading/future.h"
#include "perfetto/ext/base/threading/stream.h"

namespace perfetto {
namespace protos {
class TracePoolCreateArgs;
class TracePoolCreateResponse;

class TracePoolChangeTracesArgs;
class TracePoolChangeTracesResponse;

class TracePoolQueryArgs;
class TracePoolQueryResponse;

class TracePoolDestroyArgs;
class TracePoolDestroyResponse;
}  // namespace protos
}  // namespace perfetto

namespace perfetto {
namespace trace_processor {
namespace cloud {

class Worker;

// Interface for a CloudTraceProcessor "Manager".
//
// See CloudTraceProcessorManager RPC service for high-level documentation.
class Manager {
 public:
  virtual ~Manager();

  // Returns an in-process implementation of the Manager, given a group of
  // workers which can be delegated to.
  //
  // Note that the passed workers instances can be "remote" (i.e. in another
  // process or even on another machine); the returned manager will gracefully
  // handle this.
  static std::unique_ptr<Manager> CreateInProcess(
      std::vector<std::unique_ptr<Worker>> workers);

  // Creates a TracePool with the specified arguments.
  virtual base::StatusOrFuture<protos::TracePoolCreateResponse> TracePoolCreate(
      const protos::TracePoolCreateArgs&) = 0;

  //
  virtual base::StatusOrStream<protos::TracePoolQueryResponse> TracePoolQuery(
      const protos::TracePoolQueryArgs&) = 0;
  virtual base::StatusOrFuture<protos::TracePoolChangeTracesResponse>
  TracePoolChangeTraces(const protos::TracePoolChangeTracesArgs&) = 0;
  virtual base::StatusOrFuture<protos::TracePoolDestroyResponse>
  TracePoolDestroy(const protos::TracePoolDestroyArgs&) = 0;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_MANAGER_H_
