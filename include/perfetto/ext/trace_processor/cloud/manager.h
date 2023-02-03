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
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/status_or.h"

namespace perfetto {
namespace protos {
namespace gen {

class TracePoolChangeTracesArgs;
class TracePoolQueryArgs;
class TracePoolQueryResponse;

class SessionLoadTracesArgs;
class SessionLoadTracesResponse;
class SessionQueryArgs;
class SessionQueryResponse;

}  // namespace gen
}  // namespace protos
}  // namespace perfetto

namespace perfetto {
namespace trace_processor {
namespace cloud {

class TracePool;
class Session;

class Manager {
 public:
  virtual ~Manager();

  virtual base::StatusOrFuture<std::unique_ptr<TracePool>> NewTracePool() = 0;
  virtual base::StatusOrFuture<std::unique_ptr<Session>> NewSession() = 0;
};

class TracePool {
 public:
  using ChangeTracesArgs = protos::gen::TracePoolChangeTracesArgs;
  using QueryArgs = protos::gen::TracePoolQueryArgs;
  using QueryResponse = protos::gen::TracePoolQueryResponse;

  virtual ~TracePool();

  virtual base::StatusFuture ChangeTraces(const ChangeTracesArgs&) = 0;
  virtual base::StatusOrStream<QueryResponse> Query(const QueryArgs&) = 0;
};

class Session {
 public:
  using LoadTracesArgs = protos::gen::SessionLoadTracesArgs;
  using LoadTracesResponse = protos::gen::SessionLoadTracesResponse;
  using QueryArgs = protos::gen::SessionQueryArgs;
  using QueryResponse = protos::gen::SessionQueryResponse;

  virtual ~Session();

  virtual base::StatusOrStream<LoadTracesResponse> LoadTraces(
      const LoadTracesArgs&) = 0;
  virtual base::StatusOrStream<QueryResponse> Query(const QueryArgs&) = 0;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_MANAGER_H_
