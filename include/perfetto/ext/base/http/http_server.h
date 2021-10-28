/*
 * Copyright (C) 2021 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_BASE_HTTP_HTTP_SERVER_H_
#define INCLUDE_PERFETTO_EXT_BASE_HTTP_HTTP_SERVER_H_

#include <initializer_list>
#include <list>
#include <memory>
#include <string>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/paged_memory.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/ext/base/unix_socket.h"

namespace perfetto {
namespace base {

class HttpServer_Client;

class HttpRequest {
 public:
  static constexpr size_t kOmitContentLength = static_cast<size_t>(-1);

  explicit HttpRequest(HttpServer_Client* client) { client_ = client; }
  ~HttpRequest();
  HttpRequest(const HttpRequest&) = delete;
  HttpRequest& operator=(const HttpRequest&) = delete;
  HttpRequest(HttpRequest&&) = delete;
  HttpRequest& operator=(HttpRequest&&) = delete;

  // TODO these hold onto rxbuf. Explain.
  StringView method;
  StringView uri;
  StringView origin;
  StringView body;
  int seq_id = 0;

  // TODO move to HttpConnection.
  void SendResponseHeaders(const char* http_code,
                           std::initializer_list<const char*> headers = {},
                           size_t content_length = 0);
  void SendResponseBody(const void* content, size_t content_length);
  void Shutdown();

  // All the above in one shot.
  void SendResponse(const char* http_code,
                    std::initializer_list<const char*> headers = {},
                    const void* content = nullptr,
                    size_t content_length = 0);

 private:
  bool headers_sent_ = false;
  size_t content_len_headers = 0;
  size_t content_len_actual = 0;
  HttpServer_Client* client_;
};

class WebsocketFrame {
  StringView origin;
  StringView uri;
  StringView payload;

  // TODO remove here.
  void Send(const void* payload, size_t);
};

// TODO maybe rename to connection
class HttpServer_Client {
 public:
  explicit HttpServer_Client(std::unique_ptr<UnixSocket>);
  ~HttpServer_Client();

  size_t rxbuf_avail() { return rxbuf.size() - rxbuf_used; }

  std::unique_ptr<UnixSocket> sock;
  PagedMemory rxbuf;
  size_t rxbuf_used = 0;
  bool is_websocket = false;
};

class HttpRequestHandler {
 public:
  virtual ~HttpRequestHandler();
  virtual void OnHttpRequest(HttpRequest*) = 0;
  virtual void OnWebsocketFrame(WebsocketFrame*) = 0;
};

class HttpServer : public UnixSocket::EventListener {
 public:
  using Client = HttpServer_Client;

  HttpServer(TaskRunner*, HttpRequestHandler*);
  ~HttpServer() override;
  void Start(int port);

  // This is non-null only while serving an HTTP request.
  Client* active_client() { return active_client_; }

 private:
  size_t ParseOneHttpRequest(Client* client);
  size_t ParseOneWebsocketFrame(Client* client);
  void HandleWebsocket(HttpRequest*, StringView ws_key, StringView ws_ver);

  // UnixSocket::EventListener implementation.
  void OnNewIncomingConnection(UnixSocket*,
                               std::unique_ptr<UnixSocket>) override;
  void OnConnect(UnixSocket* self, bool connected) override;
  void OnDisconnect(UnixSocket* self) override;
  void OnDataAvailable(UnixSocket* self) override;

  TaskRunner* const task_runner_;
  HttpRequestHandler* req_handler_;
  std::unique_ptr<UnixSocket> sock4_;
  std::unique_ptr<UnixSocket> sock6_;
  std::list<Client> clients_;
  Client* active_client_ = nullptr;
  // bool origin_error_logged_ = false;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_HTTP_HTTP_SERVER_H_
