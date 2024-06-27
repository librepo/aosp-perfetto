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
#include <mutex>

#include <grpcpp/channel.h>
#include <grpcpp/client_context.h>
#include <grpcpp/grpcpp.h>
#include <grpcpp/impl/service_type.h>
#include <grpcpp/security/credentials.h>
#include <grpcpp/support/channel_arguments.h>
#include <grpcpp/support/status.h>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/getopt.h"
#include "protos/perfetto/bigtrace/worker.grpc.pb.h"
#include "src/bigtrace/orchestrator/orchestrator_impl.h"

namespace perfetto {
namespace bigtrace {
namespace {

struct CommandLineOptions {
  std::string server_address;
  std::string server_port;
  std::string worker_address;
  uint16_t worker_port;
  uint64_t worker_count;
  std::string worker_address_list;
  std::string name_resolution_scheme;
};

CommandLineOptions ParseCommandLineOptions(int argc, char** argv) {
  CommandLineOptions command_line_options;

  static option long_options[] = {
      {"server_address", optional_argument, nullptr, 's'},
      {"server_port", optional_argument, nullptr, 'p'},
      {"worker_address", optional_argument, nullptr, 'w'},
      {"worker_port", optional_argument, nullptr, 'q'},
      {"num_workers", optional_argument, nullptr, 'n'},
      {"worker_list", optional_argument, nullptr, 'l'},
      {"name_resolution_scheme", optional_argument, nullptr, 'r'},
      {nullptr, 0, nullptr, 0}};
  int c;
  while ((c = getopt_long(argc, argv, "s:p:w:q:n:l:r:", long_options,
                          nullptr)) != -1) {
    switch (c) {
      case 's':
        command_line_options.server_address = optarg;
        break;
      case 'p':
        command_line_options.server_port = optarg;
        break;
      case 'w':
        command_line_options.worker_address = optarg;
        break;
      case 'q':
        command_line_options.worker_port = static_cast<uint16_t>(atoi(optarg));
        break;
      case 'n':
        command_line_options.worker_count = static_cast<uint64_t>(atoi(optarg));
        break;
      case 'l':
        command_line_options.worker_address_list = optarg;
        break;
      case 'r':
        command_line_options.name_resolution_scheme = optarg;
        break;
      default:
        PERFETTO_ELOG(
            "Usage: %s --worker_address=worker_address "
            "--worker_port=worker_port --worker_count=worker_count (OR "
            "--worker_list=\"worker_address:port,worker_address:port\")",
            argv[0]);
        break;
    }
  }

  bool has_worker_address_port_and_count =
      command_line_options.worker_count && command_line_options.worker_port &&
      !command_line_options.worker_address.empty();

  bool has_worker_list = !command_line_options.worker_address_list.empty();

  // Ensure that either a worker count + worker address is specified OR a list
  // of addresses is specified
  PERFETTO_CHECK(has_worker_address_port_and_count != has_worker_list);

  // Ensure that the worker count is greater than 0 if specified
  PERFETTO_CHECK(command_line_options.worker_count > 0 || has_worker_list);

  return command_line_options;
}

base::Status OrchestratorMain(int argc, char** argv) {
  CommandLineOptions options = ParseCommandLineOptions(argc, argv);

  std::string server_address =
      !options.server_address.empty() ? options.server_address : "0.0.0.0";
  std::string server_port =
      !options.server_port.empty() ? options.server_port : "5051";

  std::string server_socket = server_address + ":" + server_port;

  std::string worker_address =
      !options.worker_address.empty() ? options.worker_address : "127.0.0.1";
  uint16_t worker_port = options.worker_port ? options.worker_port : 5052;
  std::string worker_address_list =
      !options.worker_address_list.empty() ? options.worker_address_list : "";

  uint64_t worker_count = options.worker_count;

  // TODO(ivankc) Replace with DNS resolver
  std::string target_address = !options.name_resolution_scheme.empty()
                                   ? options.name_resolution_scheme
                                   : "ipv4:";

  if (!worker_address_list.empty()) {
    // Use a list of workers passed as an option
    target_address += worker_address_list;
  } else {
    // Use a set of n workers incrementing from a starting port
    for (uint64_t i = 0; i < worker_count; ++i) {
      std::string address =
          worker_address + ":" + std::to_string(worker_port + i) + ",";
      target_address += address;
    }
  }

  grpc::ChannelArguments args;
  args.SetLoadBalancingPolicyName("round_robin");
  auto channel = grpc::CreateCustomChannel(
      target_address, grpc::InsecureChannelCredentials(), args);
  bool connected = channel->WaitForConnected(std::chrono::system_clock::now() +
                                             std::chrono::milliseconds(5000));

  PERFETTO_CHECK(connected);

  auto stub = protos::BigtraceWorker::NewStub(channel);
  auto service = std::make_unique<OrchestratorImpl>(std::move(stub));

  // Setup the Orchestrator Server
  grpc::ServerBuilder builder;
  builder.AddListeningPort(server_socket, grpc::InsecureServerCredentials());
  builder.RegisterService(service.get());
  std::unique_ptr<grpc::Server> server(builder.BuildAndStart());
  PERFETTO_LOG("Orchestrator server listening on %s", server_socket.c_str());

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
