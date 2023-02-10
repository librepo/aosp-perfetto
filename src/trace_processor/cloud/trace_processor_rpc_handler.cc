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

#include "src/trace_processor/cloud/trace_processor_rpc_handler.h"

#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "src/trace_processor/util/status_macros.h"

#include "protos/perfetto/trace_processor/trace_processor.pbzero.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

TraceProcessorRpcHandler::~TraceProcessorRpcHandler() = default;

base::Future<base::Status> TraceProcessorRpcHandler::LoadTrace(
    base::Stream<base::StatusOr<std::string>> file_stream) {
  return std::move(file_stream)
      .Map([this](base::StatusOr<std::string> d) -> base::Future<base::Status> {
        RETURN_IF_ERROR(d.status());
        return LoadTraceRpc(std::move(*d));
      })
      .Collect(base::AllOkCollector())
      .ContinueWith([this](base::Status status) -> base::Future<base::Status> {
        RETURN_IF_ERROR(status);
        return LoadTraceRpc(base::nullopt);
      });
}

base::Future<base::Status> TraceProcessorRpcHandler::LoadTraceRpc(
    base::Optional<std::string> data) {
  protozero::HeapBuffered<protos::pbzero::TraceProcessorRpc> rpc;
  if (data) {
    // TODO(lalitm): this can be made a lot more efficient by removing the
    // copy as we will move a lot of bytes here.
    rpc->set_request(protos::pbzero::TraceProcessorRpc::TPM_APPEND_TRACE_DATA);
    rpc->set_append_trace_data(std::move(*data));
  } else {
    rpc->set_request(
        protos::pbzero::TraceProcessorRpc::TPM_FINALIZE_TRACE_DATA);
  }
  std::vector<uint8_t> rpc_serialized = rpc.SerializeAsArray();
  return TraceProcessorRpc(rpc_serialized.data(),
                           static_cast<uint32_t>(rpc_serialized.size()))
      .Map([](base::StatusOr<RpcResponse> resp) { return resp.status(); })
      .Collect(base::ToFutureCheckedCollector<base::Status>());
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
