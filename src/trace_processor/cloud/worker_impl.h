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

#include "perfetto/ext/trace_processor/cloud/worker.h"

namespace perfetto {
namespace protos {
namespace gen {

enum GroupType : int;

}  // namespace gen
}  // namespace protos
}  // namespace perfetto

namespace perfetto {
namespace trace_processor {
namespace cloud {

class WorkerImpl : public Worker {
 public:
  base::Future<base::StatusOr<std::unique_ptr<TraceGroup>>> CreateTraceGroup(
      const GroupCreateArgs&) override;
};

class TraceGroupImpl : public TraceGroup {
 public:
  explicit TraceGroupImpl(protos::gen::GroupType);

  base::StatusOrStream<SetTracesResponse> SetTraces(
      const SetTracesArgs&) override;
  base::StatusOrStream<QueryResponse> Query(const QueryArgs&) override;

 private:
  protos::gen::GroupType group_type_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_WORKER_IMPL_H_
