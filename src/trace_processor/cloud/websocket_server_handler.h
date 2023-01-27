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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_WEBSOCKET_SERVER_HANDLER_H_
#define SRC_TRACE_PROCESSOR_CLOUD_WEBSOCKET_SERVER_HANDLER_H_

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/threading/channel.h"
#include "perfetto/ext/base/futures/task_runner_poller.h"
#include "perfetto/ext/base/http/http_server.h"
#include "perfetto/ext/trace_processor/cloud/session.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class WebsocketServerHandler : public base::HttpRequestHandler {
 public:
  WebsocketServerHandler(
      base::TaskRunner*,
      std::function<std::unique_ptr<Session>()> session_factory);

 private:
  struct RpcWrapper {
    std::unique_ptr<base::Channel<std::string>> requests;
    std::unique_ptr<base::TaskRunnerPoller> poller;
  };
  void CreateSession(base::HttpServerConnection*);

  void OnHttpRequest(const base::HttpRequest&) override;
  void OnWebsocketMessage(const base::WebsocketMessage&) override;
  void OnHttpConnectionClosed(base::HttpServerConnection*) override;

  base::TaskRunner* task_runner_ = nullptr;
  std::function<std::unique_ptr<Session>()> session_factory_;

  base::FlatHashMap<base::HttpServerConnection*, RpcWrapper> rpcs_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_WEBSOCKET_SERVER_HANDLER_H_
