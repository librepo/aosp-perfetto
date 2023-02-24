/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include <grpcpp/create_channel.h>

#include "perfetto/base/status.h"

#include "protos/perfetto/trace_processor/cloud_trace_processor.grpc.pb.h"
#include "protos/perfetto/trace_processor/cloud_trace_processor.pb.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {
namespace {

base::Status ShellMain(int argc, char** argv) {
  auto stub = protos::CloudTraceProcessorManager::NewStub(grpc::CreateChannel(
      "localhost:50051", grpc::InsecureChannelCredentials()));

  {
    grpc::ClientContext context;
    protos::TracePoolCreateArgs args;
    *args.mutable_pool_name() = "android.field";
    protos::TracePoolCreateResponse resp;
    grpc::Status status = stub->TracePoolCreate(&context, args, &resp);
    PERFETTO_CHECK(status.ok());
  }
  {
    grpc::ClientContext context;
    static const char kPtr[] =
        "/usr/local/google/home/lalitm/traces/"
        "2c7c255e-38cf-67bd-5a05-60c3ddf78223.pftrace";
    protos::TracePoolChangeTracesArgs args;
    *args.mutable_pool_name() = "android.field";
    args.add_traces_to_add(kPtr);
    protos::TracePoolChangeTracesResponse resp;
    grpc::Status status = stub->TracePoolChangeTraces(&context, args, &resp);
    PERFETTO_CHECK(status.ok());
  }
  {
    grpc::ClientContext context;
    protos::TracePoolQueryArgs args;
    *args.mutable_pool_name() = "android.field";
    *args.mutable_sql_query() = "select count(1) from slice";
    protos::TracePoolQueryResponse resp;
    auto query = stub->TracePoolQuery(&context, args);
    while (query->Read(&resp)) {
      PERFETTO_ELOG("Trace: %s", resp.trace().c_str());
      PERFETTO_ELOG("Batch: %d", resp.result().batch_size());
    }
    PERFETTO_CHECK(query->Finish().ok());
  }

  base::ignore_result(argc, argv);
  return base::OkStatus();
}

}  // namespace
}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

int main(int argc, char** argv) {
  auto status = perfetto::trace_processor::cloud::ShellMain(argc, argv);
  if (!status.ok()) {
    PERFETTO_ELOG("%s", status.c_message());
    return 1;
  }
  return 0;
}
