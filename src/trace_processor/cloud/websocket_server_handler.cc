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

#include "src/trace_processor/cloud/websocket_server_handler.h"

#include <memory>

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/futures/task_runner_poller.h"
#include "perfetto/ext/base/http/http_server.h"
#include "perfetto/ext/base/threading/channel.h"
#include "perfetto/ext/base/threading/channel_read.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/ext/trace_processor/cloud/session_rpc.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace_processor/cloud_trace_processor.pbzero.h"
#include "src/protozero/proto_ring_buffer.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

std::unique_ptr<base::HttpRequestHandler>
SessionRpc::CreateWebsocketServerHandler(
    base::TaskRunner* task_runner,
    std::function<std::unique_ptr<Session>()> session_factory) {
  return std::unique_ptr<base::HttpRequestHandler>(
      new WebsocketServerHandler(task_runner, std::move(session_factory)));
}

WebsocketServerHandler::WebsocketServerHandler(
    base::TaskRunner* task_runner,
    std::function<std::unique_ptr<Session>()> session_factory)
    : task_runner_(task_runner), session_factory_(std::move(session_factory)) {}

void WebsocketServerHandler::CreateSession(base::HttpServerConnection* conn) {
  RpcWrapper wrapper;
  wrapper.requests.reset(new base::Channel<std::string>(16));
  wrapper.poller.reset(new base::TaskRunnerPoller(task_runner_));

  auto stream = base::ReadChannelStream(wrapper.requests.get());
  wrapper.poller->PollUntilComplete(
      SessionRpc::CreateServerStream(session_factory_(), std::move(stream))
          .Map([conn](std::string response) {
            conn->SendWebsocketMessage(response.data(), response.size());
            return base::FVoid();
          })
          .Collect(base::VoidCollector())
          .ContinueWith([conn](base::FVoid) {
            conn->Close();
            return base::FVoid();
          }));
  rpcs_.Insert(conn, std::move(wrapper));
}

void WebsocketServerHandler::OnHttpRequest(const base::HttpRequest& req) {
  if (req.uri == "/session" && req.is_websocket_handshake) {
    CreateSession(req.conn);
    return req.conn->UpgradeToWebsocket(req);
  }
  req.conn->SendResponseAndClose("404 Not Found");
}

void WebsocketServerHandler::OnWebsocketMessage(
    const base::WebsocketMessage& msg) {
  auto* conn = msg.conn;
  RpcWrapper* wrapper = rpcs_.Find(conn);
  if (!wrapper) {
    msg.conn->Close();
    return;
  }
  wrapper->requests->Write(msg.data.ToStdString());
}

void WebsocketServerHandler::OnHttpConnectionClosed(
    base::HttpServerConnection* conn) {
  rpcs_.Erase(conn);
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
