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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_TRACE_PROCESSOR_HANDLE_H_
#define SRC_TRACE_PROCESSOR_CLOUD_TRACE_PROCESSOR_HANDLE_H_

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "protos/perfetto/trace_processor/trace_processor.gen.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class TraceProcessorHandle {
 public:
  class Callback {
   public:
    virtual ~Callback();

    // TODO(lalitm): consider making has_more part of the proto itself.
    virtual void OnHandleResponse(
        const std::string& trace_path,
        const protos::gen::TraceProcessorRpc& response,
        bool has_more) = 0;
    virtual void OnHandleError(const std::string& trace_path,
                               base::Status status) = 0;
    virtual void OnHandleCancelRunningRpc(const std::string& trace_path) = 0;
  };

  virtual ~TraceProcessorHandle();

  virtual void ProcessRequest(const protos::gen::TraceProcessorRpc&) = 0;
  virtual void CancelRunningRpc() = 0;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_TRACE_PROCESSOR_HANDLE_H_
