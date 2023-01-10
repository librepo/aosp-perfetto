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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_MANAGER_SESSION_IMPL_H_
#define SRC_TRACE_PROCESSOR_CLOUD_MANAGER_SESSION_IMPL_H_

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/trace_processor/cloud/assigner.h"
#include "perfetto/ext/trace_processor/cloud/manager_session.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "perfetto/ext/trace_processor/cloud/worker_session.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class ManagerSessionImpl : public ManagerSession {
 public:
  explicit ManagerSessionImpl(TraceAssigner*,
                              std::vector<std::unique_ptr<WorkerSession>>,
                              std::string session_id);
  ~ManagerSessionImpl() override;

  base::Future<base::Status> Init(const std::vector<std::string>&) override;
  base::Stream<RpcResponse> TraceProcessorRpc(const uint8_t* data,
                                              uint32_t size) override;

 private:
  using WorkerSessionPtr = std::unique_ptr<WorkerSession>;
  TraceAssigner* assigner_ = nullptr;

  std::vector<std::string> traces_;
  base::FlatHashMap<std::string, WorkerSessionPtr> worker_sessions_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_MANAGER_SESSION_IMPL_H_
