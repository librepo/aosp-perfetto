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
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/http/http_server.h"
#include "perfetto/ext/base/thread_task_runner.h"
#include "perfetto/ext/base/unix_task_runner.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/ext/trace_processor/cloud/session_rpc.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {
namespace {

class FilePollable : public base::StreamPollable<base::StatusOr<std::string>> {
 public:
  FilePollable(std::string path, base::ScopedPlatformHandle);

  base::StreamPollResult<base::StatusOr<std::string>> Poll(
      base::PollContext&) override;

 private:
  std::string path_;
  base::ScopedPlatformHandle file_;
};

FilePollable::FilePollable(std::string path, base::ScopedPlatformHandle file)
    : path_(std::move(path)), file_(std::move(file)) {}

base::StreamPollResult<base::StatusOr<std::string>> FilePollable::Poll(
    base::PollContext& ctx) {
  std::string data;
  data.resize(16l * 1024);
  ssize_t res = base::Read(file_.get(), data.data(), data.size());
  if (res < 0) {
    if (base::IsAgain(errno)) {
      ctx.RegisterInterested(file_.get());
      return base::PendingPollResult();
    }
    return base::StatusOr<std::string>(
        base::ErrStatus("Error while reading file %s (errno %d: %s)",
                        path_.c_str(), errno, strerror(errno)));
  }
  if (res == 0) {
    return base::DonePollResult();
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

class HttpHandler : public base::HttpRequestHandler {
 public:
  HttpHandler(base::TaskRunner*,
              std::vector<base::TaskRunner*>,
              Environment* env);

 private:
  struct RpcWrapper {
    std::unique_ptr<SessionRpc> rpc;
  };

  void CreateSession(base::HttpServerConnection*);

  void OnHttpRequest(const base::HttpRequest&) override;
  void OnWebsocketMessage(const base::WebsocketMessage&) override;
  void OnHttpConnectionClosed(base::HttpServerConnection*) override;

  base::TaskRunner* task_runner_ = nullptr;
  std::vector<base::TaskRunner*> task_runner_thread_pool_;
  Environment* env_;

  base::FlatHashMap<base::HttpServerConnection*, RpcWrapper> rpcs_;
};

HttpHandler::HttpHandler(base::TaskRunner* task_runner,
                         std::vector<base::TaskRunner*> task_runner_thread_pool,
                         Environment* env)
    : task_runner_(task_runner),
      task_runner_thread_pool_(task_runner_thread_pool),
      env_(env) {}

void HttpHandler::CreateSession(base::HttpServerConnection* conn) {
  std::vector<std::unique_ptr<Session>> workers;
  workers.emplace_back(
      Session::CreateWorkerInstance(task_runner_thread_pool_, env_));

  std::unique_ptr<Session> manager =
      Session::CreateManagerInstance(std::move(workers));
  std::unique_ptr<SessionRpc> rpc(
      new SessionRpc(task_runner_, std::move(manager)));
  rpc->SetRpcResponseFunction([conn](const void* ptr, uint32_t size) {
    if (!ptr) {
      conn->Close();
      return;
    }
    conn->SendWebsocketMessage(ptr, size);
  });
  rpcs_.Insert(conn, RpcWrapper{std::move(rpc)});
}

void HttpHandler::OnHttpRequest(const base::HttpRequest& req) {
  if (req.uri == "/session" && req.is_websocket_handshake) {
    CreateSession(req.conn);
    return req.conn->UpgradeToWebsocket(req);
  }
  req.conn->SendResponseAndClose("404 Not Found");
}

void HttpHandler::OnWebsocketMessage(const base::WebsocketMessage& msg) {
  auto* conn = msg.conn;
  RpcWrapper* wrapper = rpcs_.Find(conn);
  if (!wrapper) {
    msg.conn->Close();
    return;
  }
  wrapper->rpc.get()->OnRpcRequest(msg.data.data(), msg.data.size());
}

void HttpHandler::OnHttpConnectionClosed(base::HttpServerConnection* conn) {
  rpcs_.Erase(conn);
}

base::Status WorkerMain(int, char**) {
  std::vector<base::ThreadTaskRunner> threads;
  std::vector<base::TaskRunner*> tp_task_runners;

  uint32_t available_cpus = std::thread::hardware_concurrency();
  uint32_t cores = available_cpus < 2 ? 1 : available_cpus - 1;
  for (uint32_t i = 0; i < cores; ++i) {
    threads.emplace_back(
        base::ThreadTaskRunner::CreateAndStart("trace-processor-thread"));
    tp_task_runners.emplace_back(threads.back().get());
  }

  base::UnixTaskRunner task_runner;
  EnvironmentImpl env;
  HttpHandler handler(&task_runner, std::move(tp_task_runners), &env);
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
