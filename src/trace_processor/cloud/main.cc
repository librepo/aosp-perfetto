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
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <grpcpp/security/server_credentials.h>
#include <grpcpp/server.h>
#include <grpcpp/server_builder.h>
#include <grpcpp/support/status.h>
#include <grpcpp/support/sync_stream.h>

#include "perfetto/base/compiler.h"
#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/http/http_server.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/periodic_task.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/thread_task_runner.h"
#include "perfetto/ext/base/threading/channel.h"
#include "perfetto/ext/base/threading/future.h"
#include "perfetto/ext/base/threading/poll.h"
#include "perfetto/ext/base/threading/stream.h"
#include "perfetto/ext/base/threading/task_runner_poller.h"
#include "perfetto/ext/base/threading/thread_pool.h"
#include "perfetto/ext/base/threading/util.h"
#include "perfetto/ext/base/unix_task_runner.h"
#include "perfetto/ext/base/waitable_event.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "src/protozero/proto_ring_buffer.h"
#include "src/trace_processor/cloud/manager_impl.h"
#include "src/trace_processor/cloud/worker_impl.h"
#include "src/trace_processor/util/status_macros.h"

#include "protos/perfetto/trace_processor/cloud_trace_processor.grpc.pb.h"
#include "protos/perfetto/trace_processor/cloud_trace_processor.pb.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {
namespace {

class FilePollable : public base::StreamPollable<base::StatusOr<std::string>> {
 public:
  FilePollable(std::string path, base::ScopedPlatformHandle);

  base::StreamPollResult<base::StatusOr<std::string>> PollNext(
      base::PollContext*) override;

 private:
  std::string path_;
  base::ScopedPlatformHandle file_;
};

FilePollable::FilePollable(std::string path, base::ScopedPlatformHandle file)
    : path_(std::move(path)), file_(std::move(file)) {}

base::StreamPollResult<base::StatusOr<std::string>> FilePollable::PollNext(
    base::PollContext* ctx) {
  std::string data;
  data.resize(16l * 1024);
  ssize_t res = base::Read(file_.get(), data.data(), data.size());
  if (res == 0) {
    return base::DonePollResult();
  }
  if (res < 0) {
    if (base::IsAgain(errno)) {
      ctx->RegisterInterested(file_.get());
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

class Context {
 public:
  explicit Context(std::unique_ptr<Manager> manager)
      : task_runner_(base::ThreadTaskRunner::CreateAndStart()),
        manager_(std::move(manager)),
        poller_(task_runner_.get()) {}

  template <typename T>
  grpc::Status SpawnAndSet(
      grpc::ServerContext* ctx,
      T* res,
      std::function<base::StatusOrFuture<T>(Manager*)> fn) {
    auto spawned = poller_.Spawn<base::StatusOr<T>>(
        [this, fn = std::move(fn)]() { return fn(manager_.get()); });

    base::Optional<base::StatusOr<T>> opt_res;
    ForEach<base::StatusOr<T>>(ctx, spawned.channel(),
                               [&opt_res](base::StatusOr<T> value) {
                                 PERFETTO_CHECK(!opt_res.has_value());
                                 opt_res = std::move(value);
                               });
    PERFETTO_CHECK(opt_res.has_value());
    if (opt_res->ok()) {
      *res = opt_res->value();
      return grpc::Status::OK;
    }
    return grpc::Status(grpc::StatusCode::INTERNAL,
                        opt_res->status().message());
  }

  template <typename T>
  grpc::Status SpawnAndWrite(
      grpc::ServerContext* ctx,
      grpc::ServerWriter<T>* writer,
      std::function<base::StatusOrStream<T>(Manager*)> fn) {
    auto spawned = poller_.SpawnStream<base::StatusOr<T>>(
        [this, fn = std::move(fn)]() { return fn(manager_.get()); });

    grpc::Status status = grpc::Status::OK;
    ForEach<base::StatusOr<T>>(
        ctx, spawned.channel(), [&status, writer](base::StatusOr<T> value) {
          if (!value.ok()) {
            status = grpc::Status(grpc::StatusCode::INTERNAL,
                                  value.status().message());
            return;
          }
          writer->Write(value.value());
        });
    return status;
  }

 private:
  template <typename T>
  void ForEach(grpc::ServerContext* ctx,
               base::Channel<T>* channel,
               std::function<void(T)> fn) {
    base::UnixTaskRunner runner;
    runner.AddFileDescriptorWatch(channel->read_fd(), [&runner, fn, channel]() {
      auto r = channel->ReadNonBlocking();
      if (!r.item.has_value() && r.is_closed) {
        runner.Quit();
        return;
      }
      if (!r.item.has_value()) {
        return;
      }
      fn(std::move(r.item.value()));
    });

    base::PeriodicTask task(&runner);
    base::PeriodicTask::Args args;
    args.period_ms = 500;
    args.start_first_task_immediately = true;
    args.task = [ctx, &runner]() {
      if (ctx->IsCancelled()) {
        runner.Quit();
      }
    };
    task.Start(args);
    runner.Run();
  }

  base::ThreadTaskRunner task_runner_;
  std::unique_ptr<Manager> manager_;
  base::TaskRunnerPoller poller_;
};

class ServiceImpl : public protos::CloudTraceProcessorManager::Service {
 public:
  explicit ServiceImpl(std::unique_ptr<Context> context)
      : context_(std::move(context)) {}

  grpc::Status TracePoolCreate(
      grpc::ServerContext* ctx,
      const protos::TracePoolCreateArgs* req,
      protos::TracePoolCreateResponse* response) override {
    PERFETTO_ELOG("TracePoolCreate");
    return context_->SpawnAndSet<protos::TracePoolCreateResponse>(
        ctx, response,
        [&req = *req](Manager* mgr) { return mgr->TracePoolCreate(req); });
  }

  grpc::Status TracePoolChangeTraces(
      grpc::ServerContext* ctx,
      const protos::TracePoolChangeTracesArgs* req,
      protos::TracePoolChangeTracesResponse* response) override {
    PERFETTO_ELOG("TracePoolChangeTraces");
    return context_->SpawnAndSet<protos::TracePoolChangeTracesResponse>(
        ctx, response, [&req = *req](Manager* mgr) {
          return mgr->TracePoolChangeTraces(req);
        });
  }

  grpc::Status TracePoolQuery(
      grpc::ServerContext* ctx,
      const protos::TracePoolQueryArgs* req,
      grpc::ServerWriter<protos::TracePoolQueryResponse>* writer) override {
    PERFETTO_ELOG("TracePoolQuery");
    return context_->SpawnAndWrite<protos::TracePoolQueryResponse>(
        ctx, writer,
        [&req = *req](Manager* mgr) { return mgr->TracePoolQuery(req); });
  }

  grpc::Status TracePoolDestroy(
      grpc::ServerContext* ctx,
      const protos::TracePoolDestroyArgs* req,
      protos::TracePoolDestroyResponse* response) override {
    PERFETTO_ELOG("TracePoolDestroy");
    return context_->SpawnAndSet<protos::TracePoolDestroyResponse>(
        ctx, response,
        [&req = *req](Manager* mgr) { return mgr->TracePoolDestroy(req); });
  }

 private:
  std::unique_ptr<Context> context_;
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
  EnvironmentImpl env;

  uint32_t available_cpus = std::thread::hardware_concurrency();
  uint32_t cores = available_cpus < 2 ? 1 : available_cpus - 1;
  base::ThreadPool pool(cores);

  std::vector<std::unique_ptr<Worker>> workers;
  workers.emplace_back(std::unique_ptr<Worker>(new WorkerImpl(&env, &pool)));

  std::string server_address("0.0.0.0:50051");
  std::unique_ptr<Manager> manager(new ManagerImpl(std::move(workers)));
  std::unique_ptr<Context> context(new Context(std::move(manager)));
  ServiceImpl service(std::move(context));

  grpc::ServerBuilder builder;
  builder.AddListeningPort(server_address, grpc::InsecureServerCredentials());
  builder.RegisterService(&service);
  std::unique_ptr<grpc::Server> server(builder.BuildAndStart());
  server->Wait();
  return base::OkStatus();
}

}  // namespace

Environment::~Environment() = default;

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
