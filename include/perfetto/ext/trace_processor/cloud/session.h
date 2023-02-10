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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_SESSION_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_SESSION_H_

#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/threading/thread_pool.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"

#include <functional>
#include <memory>
#include <vector>

namespace perfetto {
namespace trace_processor {
namespace cloud {

struct RpcResponse {
  std::string rpc_bytes;
  std::string trace;
};

class Session {
 public:
  static std::unique_ptr<Session> CreateManagerInstance(
      std::vector<std::unique_ptr<Session>> worker_sessions);
  static std::unique_ptr<Session> CreateWorkerInstance(
      base::ThreadPool*,
      std::unique_ptr<Environment> env);

  virtual ~Session();

  virtual base::Future<base::Status> SetTraces(
      const std::vector<std::string>&) = 0;
  virtual base::Stream<base::StatusOr<RpcResponse>> TraceProcessorRpc(
      const uint8_t* data,
      uint32_t size) = 0;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_SESSION_H_
