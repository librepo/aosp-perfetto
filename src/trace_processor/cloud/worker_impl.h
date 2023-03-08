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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_WORKER_IMPL_H_
#define SRC_TRACE_PROCESSOR_CLOUD_WORKER_IMPL_H_

#include <vector>

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/threading/thread_pool.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "src/trace_processor/cloud/trace_processor_wrapper.h"

namespace perfetto {
namespace protos {

enum GroupType : int;

}  // namespace protos
}  // namespace perfetto

namespace perfetto {
namespace trace_processor {
namespace cloud {

class WorkerImpl : public Worker {
 public:
  explicit WorkerImpl(Environment*, base::ThreadPool*);

  base::StatusOrFuture<protos::GroupCreateResponse> TraceGroupCreate(
      const protos::GroupCreateArgs&) override;
  base::StatusOrStream<protos::GroupSetTracesResponse> TraceGroupSetTraces(
      const protos::GroupSetTracesArgs&) override;
  base::StatusOrStream<protos::GroupQueryResponse> TraceGroupQuery(
      const protos::GroupQueryArgs&) override;
  base::StatusOrFuture<protos::GroupDestroyResponse> TraceGroupDestroy(
      const protos::GroupDestroyArgs&) override;

 private:
  struct TraceGroup {
    std::vector<std::unique_ptr<TraceProcessorWrapper>> tps;
  };
  Environment* environment_ = nullptr;
  base::ThreadPool* thread_pool_ = nullptr;
  base::FlatHashMap<std::string, TraceGroup> groups_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_WORKER_IMPL_H_
