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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_MANAGER_IMPL_H_
#define SRC_TRACE_PROCESSOR_CLOUD_MANAGER_IMPL_H_

#include <memory>
#include <vector>

#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"

namespace perfetto {
namespace protos {
namespace gen {

class GroupCreateArgs;

}  // namespace gen
}  // namespace protos
}  // namespace perfetto

namespace perfetto {
namespace trace_processor {
namespace cloud {

class ManagerImpl : public Manager {
 public:
  explicit ManagerImpl(std::vector<std::unique_ptr<Worker>> workers);

  base::StatusOrFuture<std::unique_ptr<TracePool>> NewTracePool() override;
  base::StatusOrFuture<std::unique_ptr<Session>> NewSession() override;

 private:
  using TraceGroups = std::vector<std::unique_ptr<TraceGroup>>;
  base::StatusOrFuture<TraceGroups> CreateGroupsFuture(
      const protos::gen::GroupCreateArgs&);

  std::vector<std::unique_ptr<Worker>> workers_;
};

class TracePoolImpl : public TracePool {
 public:
  explicit TracePoolImpl(std::vector<std::unique_ptr<TraceGroup>>);

  base::StatusFuture ChangeTraces(const ChangeTracesArgs&) override;
  base::StatusOrStream<QueryResponse> Query(const QueryArgs&) override;

 private:
  std::vector<std::string> loaded_traces_;
  std::vector<std::unique_ptr<TraceGroup>> groups_;
};

class SessionImpl : public Session {
 public:
  explicit SessionImpl(std::vector<std::unique_ptr<TraceGroup>>);

  base::StatusOrStream<LoadTracesResponse> LoadTraces(
      const LoadTracesArgs&) override;
  base::StatusOrStream<QueryResponse> Query(const QueryArgs&) override;

 private:
  std::vector<std::string> loaded_traces_;
  std::vector<std::unique_ptr<TraceGroup>> groups_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_MANAGER_IMPL_H_
