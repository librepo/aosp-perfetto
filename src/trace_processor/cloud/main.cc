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

#include <fcntl.h>
#include <cerrno>
#include <cstddef>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <grpcpp/security/server_credentials.h>
#include <grpcpp/server.h>
#include <grpcpp/server_builder.h>
#include <grpcpp/support/status.h>

#include "perfetto/base/compiler.h"
#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/futures/task_runner_poller.h"
#include "perfetto/ext/base/http/http_server.h"
#include "perfetto/ext/base/thread_task_runner.h"
#include "perfetto/ext/base/threading/channel.h"
#include "perfetto/ext/base/threading/thread_pool.h"
#include "perfetto/ext/base/unix_task_runner.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/ext/trace_processor/cloud/session_rpc.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace_processor/cloud_trace_processor.grpc.pb.h"
#include "src/protozero/proto_ring_buffer.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {
namespace {

class FilePollable : public base::StreamPollable<base::StatusOr<std::string>> {
 public:
  FilePollable(std::string path, base::ScopedPlatformHandle);

  base::StreamPollResult<base::StatusOr<std::string>> PollNext(
      base::PollContext&) override;

 private:
  std::string path_;
  base::ScopedPlatformHandle file_;
};

FilePollable::FilePollable(std::string path, base::ScopedPlatformHandle file)
    : path_(std::move(path)), file_(std::move(file)) {}

base::StreamPollResult<base::StatusOr<std::string>> FilePollable::PollNext(
    base::PollContext& ctx) {
  std::string data;
  data.resize(16l * 1024);
  ssize_t res = base::Read(file_.get(), data.data(), data.size());
  if (res == 0) {
    return base::DonePollResult();
  }
  if (res < 0) {
    if (base::IsAgain(errno)) {
      ctx.RegisterInterested(file_.get());
      return base::PendingPollResult();
    }
    return base::StatusOr<std::string>(
        base::ErrStatus("Error while reading file %s (errno %d: %s)",
                        path_.c_str(), errno, strerror(errno)));
  }
  data.resize(static_cast<size_t>(res));
  return base::StatusOr<std::string>(data);
}

class EnvironmentImpl : public Environment {
 public:
  base::StatusOr<base::Stream<base::StatusOr<std::string>>> ReadFile(
      const std::string& path) override;
};

class CloudTraceProcessorWorkerServiceImpl
    : public protos::CloudTraceProcessorWorker::Service {
  grpc::Status TraceGroupCreate(
      grpc::ServerContext* context,
      const protos::GroupCreateArgs* request,
      grpc::ServerWriter<protos::GroupCreateResponse>* writer) override {
    base::ignore_result(context, request, writer);
    return grpc::Status::OK;
  }

  grpc::Status TraceGroupSetTraces(
      grpc::ServerContext* context,
      const protos::GroupSetTracesArgs* request,
      protos::GroupSetTracesResponse* response) override {
    base::ignore_result(context, request, response);
    return grpc::Status::OK;
  }

  grpc::Status TraceGroupQuery(
      grpc::ServerContext* context,
      const protos::GroupQueryArgs* request,
      grpc::ServerWriter<protos::GroupQueryResponse>* writer) override {
    base::ignore_result(context, request, writer);
    return grpc::Status::OK;
  }

  grpc::Status TraceGroupDestroy(
      grpc::ServerContext* context,
      const protos::GroupDestroyArgs* request,
      protos::GroupDestroyResponse* response) override {
    base::ignore_result(context, request, response);
    return grpc::Status::OK;
  }
};

base::StatusOr<base::Stream<base::StatusOr<std::string>>>
EnvironmentImpl::ReadFile(const std::string& path) {
  auto file = base::OpenFile(path, O_RDONLY | O_NONBLOCK);
  if (!file) {
    return base::ErrStatus("Unable to open file %s", path.c_str());
  }
  return base::MakeStream<FilePollable>(path, std::move(file));
}

base::Status WorkerMain(int, char**) {
  std::vector<base::ThreadTaskRunner> threads;
  std::vector<base::TaskRunner*> tp_task_runners;

  uint32_t available_cpus = std::thread::hardware_concurrency();
  uint32_t cores = available_cpus < 2 ? 1 : available_cpus - 1;
  base::ThreadPool pool(cores);

  std::string server_address("0.0.0.0:50051");
  CloudTraceProcessorWorkerServiceImpl service;

  grpc::ServerBuilder builder;
  builder.AddListeningPort(server_address, grpc::InsecureServerCredentials());
  builder.RegisterService(&service);
  std::unique_ptr<grpc::Server> server(builder.BuildAndStart());
  std::cout << "Server listening on " << server_address << std::endl;
  server->Wait();
  return base::OkStatus();
}

}  // namespace
}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

int main(int argc, char** argv) {
  auto status = perfetto::trace_processor::cloud::WorkerMain(argc, argv);
  if (!status.ok()) {
    PERFETTO_ELOG("%s", status.c_message());
    return 1;
  }
  return 0;
}
