/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include <chrono>
#include <memory>
#include <vector>

#include <grpcpp/grpcpp.h>

#include "perfetto/base/status.h"
#include "protos/perfetto/bigtrace/orchestrator.grpc.pb.h"
#include "protos/perfetto/bigtrace/orchestrator.pb.h"
#include "protos/perfetto/bigtrace/worker.grpc.pb.h"
#include "protos/perfetto/bigtrace/worker.pb.h"

namespace perfetto {
namespace bigtrace {
namespace {

class OrchestratorImpl final : public protos::BigtraceOrchestrator::Service {
  grpc::Status TraceListQuery(
      grpc::ServerContext*,
      const protos::TraceListQueryArgs*,
      grpc::ServerWriter<protos::TraceListQueryResponse>*) override {
    return grpc::Status::OK;
  }
};

base::Status OrchestratorMain(int, char**) {
  // Setup the Orchestrator Server
  std::string server_address("localhost:5051");
  auto service = std::make_unique<OrchestratorImpl>();
  grpc::ServerBuilder builder;
  builder.RegisterService(service.get());
  builder.AddListeningPort(server_address, grpc::InsecureServerCredentials());

  // Setup the Orchestrator Client
  std::string target_address("localhost:5052");
  auto channel =
      grpc::CreateChannel(target_address, grpc::InsecureChannelCredentials());
  bool connected = channel->WaitForConnected(std::chrono::system_clock::now() +
                                             std::chrono::milliseconds(5000));

  PERFETTO_LOG("Connected to worker on: %s", target_address.c_str());

  auto stub = protos::BigtraceWorker::NewStub(channel);
  grpc::ClientContext context;
  protos::QueryTraceArgs args;
  protos::QueryTraceResponse response;
  std::string trace = "trace_arg";
  std::string query = "sql_query_arg";

  args.set_trace(trace);
  args.set_sql_query(query);

  std::unique_ptr<grpc::ClientReader<protos::QueryTraceResponse>> reader(
      stub->QueryTrace(&context, args));

  while (reader->Read(&response)) {
    std::string response_trace = response.trace();
    protos::QueryResult response_queryresult = response.result();

    PERFETTO_LOG("Received response with trace: %s", response_trace.c_str());
  }

  PERFETTO_CHECK(connected);

  // Build and start the Orchestrator server
  std::unique_ptr<grpc::Server> server(builder.BuildAndStart());
  PERFETTO_LOG("Orchestrator server listening on %s", server_address.c_str());

  server->Wait();

  return base::OkStatus();
}

}  // namespace
}  // namespace bigtrace
}  // namespace perfetto

int main(int argc, char** argv) {
  auto status = perfetto::bigtrace::OrchestratorMain(argc, argv);
  if (!status.ok()) {
    fprintf(stderr, "%s\n", status.c_message());
    return 1;
  }
  return 0;
}
