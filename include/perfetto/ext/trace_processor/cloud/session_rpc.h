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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_SESSION_RPC_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_SESSION_RPC_H_

#include <functional>
#include <memory>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/http/http_server.h"
#include "perfetto/ext/base/threading/channel.h"
#include "perfetto/ext/trace_processor/cloud/session.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class SessionRpc {
 public:
  using RequestWriter = std::function<base::Status(std::string request)>;

  static std::unique_ptr<Session> CreateClientSession(
      RequestWriter request_writer,
      base::Stream<std::string> responses);

  static base::Stream<std::string> CreateServerStream(
      std::unique_ptr<Session>,
      base::Stream<std::string> requests);

  static std::unique_ptr<base::HttpRequestHandler> CreateWebsocketServerHandler(
      base::TaskRunner*,
      std::function<std::unique_ptr<Session>()> session_factory);
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_SESSION_RPC_H_
