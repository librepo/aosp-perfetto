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

#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/threading/channel.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/futures/task_runner_poller.h"
#include "perfetto/ext/base/http/http_server.h"
#include "perfetto/ext/base/thread_task_runner.h"
#include "perfetto/ext/base/threading/thread_pool.h"
#include "perfetto/ext/base/unix_task_runner.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/ext/trace_processor/cloud/session_rpc.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace_processor/cloud_trace_processor.pbzero.h"
#include "src/protozero/proto_ring_buffer.h"
#include "src/trace_processor/cloud/websocket_server_handler.h"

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

  base::UnixTaskRunner task_runner;
  WebsocketServerHandler handler(&task_runner, [&pool]() {
    std::vector<std::unique_ptr<Session>> workers;
    std::unique_ptr<Environment> env(new EnvironmentImpl());
    workers.emplace_back(Session::CreateWorkerInstance(&pool, std::move(env)));
    return Session::CreateManagerInstance(std::move(workers));
  });
  base::HttpServer server(&task_runner, &handler);
  server.AddAllowedOrigin("http://127.0.0.1:10000");
  server.Start(9000);
  task_runner.Run();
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
