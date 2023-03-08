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

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/threading/future.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"

namespace perfetto {
namespace protos {

class GroupCreateArgs;

}  // namespace protos
}  // namespace perfetto

namespace perfetto {
namespace trace_processor {
namespace cloud {

class ManagerImpl : public Manager {
 public:
  explicit ManagerImpl(std::vector<std::unique_ptr<Worker>> workers);

  base::StatusOrStream<protos::TracePoolQueryResponse> TracePoolQuery(
      const protos::TracePoolQueryArgs&) override;
  base::StatusOrFuture<protos::TracePoolCreateResponse> TracePoolCreate(
      const protos::TracePoolCreateArgs&) override;
  base::StatusOrFuture<protos::TracePoolChangeTracesResponse>
  TracePoolChangeTraces(const protos::TracePoolChangeTracesArgs&) override;
  base::StatusOrFuture<protos::TracePoolDestroyResponse> TracePoolDestroy(
      const protos::TracePoolDestroyArgs&) override;

 private:
  struct TracePool {
    std::vector<std::string> group_ids;
    std::vector<std::string> loaded_traces;
  };
  base::StatusOrFuture<ManagerImpl::TracePool> CreateGroupsFuture(
      const protos::GroupCreateArgs&);

  std::vector<std::unique_ptr<Worker>> workers_;
  base::FlatHashMap<std::string, TracePool> pools_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_MANAGER_IMPL_H_
