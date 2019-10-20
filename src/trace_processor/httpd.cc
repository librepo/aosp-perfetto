/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/trace_processor/httpd.h"

#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>

#include <map>
#include <string>

#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/base/unix_task_runner.h"
#include "src/trace_processor/rpc.h"

#include "protos/perfetto/trace_processor/raw_query.pbzero.h"

namespace perfetto {
namespace trace_processor {

namespace {

constexpr size_t kMaxRequestSize = 32 * 1024 * 1024;  // 32 MiB
constexpr auto kBlocking = base::UnixSocket::BlockingMode::kBlocking;

struct Client {
  Client(std::unique_ptr<base::UnixSocket> s) : sock(std::move(s)) {}
  std::unique_ptr<base::UnixSocket> sock;
  std::string rxbuf;
};

void Append(std::vector<char>& buf, const char* str) {
  buf.insert(buf.end(), str, str + strlen(str));
}

void Append(std::vector<char>& buf, const std::string& str) {
  buf.insert(buf.end(), str.begin(), str.end());
}

void HttpReply(base::UnixSocket* sock,
               const char* http_code,
               std::initializer_list<const char*> headers = {},
               const uint8_t* body = nullptr,
               size_t body_len = 0) {
  std::vector<char> response;
  Append(response, "HTTP/1.1 ");
  Append(response, http_code);
  Append(response, "\r\n");
  for (const char* hdr : headers) {
    Append(response, hdr);
    Append(response, "\r\n");
  }
  Append(response, "Content-Length: ");
  Append(response, std::to_string(body_len));
  Append(response, "\r\n");
  Append(response, "Connection: Keep-Alive\r\n");
  Append(response, "Keep-Alive: timeout=5, max=1000\r\n");
  Append(response, "\r\n");  // End-of-headers marker
  sock->Send(response.data(), response.size(), /*fd=*/-1, kBlocking);
  if (body_len)
    sock->Send(body, body_len, /*fd=*/-1, kBlocking);
  // sock->Shutdown(/*notify=*/true);
}

void ShutdownBadRequest(base::UnixSocket* sock) {
  HttpReply(sock, "500 Bad Request");
  sock->Shutdown(/*notify=*/true);
}

}  // namespace

class Httpd::Server : public base::UnixSocket::EventListener {
 public:
  Server(int port);
  ~Server() override;
  void Run();

 private:
  void HandleRequest(Client*,
                     const std::string& method,
                     const std::string& uri,
                     const std::string& origin,
                     const std::string& body);
  void OnNewIncomingConnection(base::UnixSocket*,
                               std::unique_ptr<base::UnixSocket>) override;
  void OnConnect(base::UnixSocket* self, bool connected) override;
  void OnDisconnect(base::UnixSocket* self) override;
  void OnDataAvailable(base::UnixSocket* self) override;

  Rpc trace_processor_rpc_;
  base::UnixTaskRunner task_runner_;
  std::unique_ptr<base::UnixSocket> sock_;
  std::vector<Client> clients_;
};

Httpd::Server::~Server() = default;

Httpd::Server::Server(int port) : trace_processor_rpc_() {
  std::string addr = "tcp://127.0.0.1:" + std::to_string(port);
  PERFETTO_ILOG("[HTTP] Starting RPC server on %s", addr.c_str());
  sock_ = base::UnixSocket::Listen(addr, this, &task_runner_,
                                   base::SockType::kTcpStream);
}

void Httpd::Server::Run() {
  task_runner_.Run();
}

void Httpd::Server::OnNewIncomingConnection(
    base::UnixSocket*,
    std::unique_ptr<base::UnixSocket> sock) {
  PERFETTO_DLOG("[HTTP] New connection");
  clients_.emplace_back(std::move(sock));
}

void Httpd::Server::OnConnect(base::UnixSocket*, bool) {}

void Httpd::Server::OnDisconnect(base::UnixSocket* sock) {
  PERFETTO_DLOG("[HTTP] Client disconnected");
  for (auto it = clients_.begin(); it != clients_.end(); ++it) {
    if (it->sock.get() == sock) {
      clients_.erase(it);
      return;
    }
  }
  PERFETTO_FATAL("[HTTP] untracked client in OnDisconnect()");
}

void Httpd::Server::OnDataAvailable(base::UnixSocket* sock) {
  Client* client = nullptr;
  for (auto it = clients_.begin(); it != clients_.end() && !client; ++it)
    client = (it->sock.get() == sock) ? &*it : nullptr;
  PERFETTO_DCHECK(client);
  auto& rxbuf = client->rxbuf;
  size_t cur_size = rxbuf.size();
  static constexpr size_t kReadSize = 1024 * 64;
  rxbuf.resize(cur_size + kReadSize);
  size_t rsize = sock->Receive(&rxbuf[cur_size], kReadSize);
  rxbuf.resize(cur_size + rsize);
  if (rxbuf.size() > kMaxRequestSize)
    return ShutdownBadRequest(sock);

  // This section (until the end of the for loop) parses the HTTP header. It
  // early-returns if the header is not fully received yet, in the hope that the
  // next call will append more data to the buffer and get there.
  size_t pos = 0;
  size_t body_start = 0;
  size_t content_len = 0;
  bool first_line_seen = false;
  std::string method;
  std::string uri;
  std::string origin;
  for (;;) {
    size_t next = rxbuf.find("\r\n", pos);
    size_t col;
    if (next == std::string::npos)
      break;
    if (!first_line_seen) {
      first_line_seen = true;
      size_t space = rxbuf.find(' ');
      if (space == std::string::npos || space >= rxbuf.size() - 2)
        return ShutdownBadRequest(sock);
      method = base::ToUpper(rxbuf.substr(0, space));
      uri = rxbuf.substr(space + 1, rxbuf.find(' ', space + 1) - space - 1);
      uri = base::ToLower(uri);
    } else if (next == pos) {
      body_start = next + 2;
      break;
    } else if ((col = rxbuf.find(":", pos)) < next) {
      std::string hdr_name(&rxbuf[pos], col - pos);
      std::string hdr_value(&rxbuf[col + 1], next - col - 1);
      hdr_name = base::ToLower(hdr_name);
      hdr_value = base::StripPrefix(hdr_value, " ");
      if (hdr_name == "content-length") {
        content_len = static_cast<size_t>(atoi(hdr_value.c_str()));
      } else if (hdr_name == "origin") {
        origin = base::ToLower(hdr_value);
      }
    }
    pos = next + 2;
  }

  // If we have a full header but not yet the full body, return and try again
  // next time we receive some other data.
  if (!body_start || rxbuf.size() < body_start + content_len)
    return;  // Wait to get the whole body data.

  rxbuf.erase(0, body_start);
  HandleRequest(client, method, uri, origin, rxbuf);
  rxbuf.erase(0, content_len);
}

void Httpd::Server::HandleRequest(Client* client,
                                  const std::string& method,
                                  const std::string& uri,
                                  const std::string& origin,
                                  const std::string& body) {
  PERFETTO_DLOG("[HTTP] %s %s (body: %zu bytes, origin: %s)", method.c_str(),
                uri.c_str(), body.size(), origin.c_str());
  std::string allow_origin_hdr = "Access-Control-Allow-Origin: " + origin;
  std::initializer_list<const char*> headers = {
      "Content-Type: application/x-protobuf", allow_origin_hdr.c_str()};

  if (method == "OPTIONS") {
    // CORS headers.
    return HttpReply(client->sock.get(), "204 No Content",
                     {
                         allow_origin_hdr.c_str(),
                         "Access-Control-Allow-Methods: POST, GET, OPTIONS",
                         "Access-Control-Allow-Headers: *",
                         "Access-Control-Max-Age: 86400",
                     });
  }

  if (uri == "/parse") {
    trace_processor_rpc_.Parse(reinterpret_cast<const uint8_t*>(body.data()),
                               body.size());
    return HttpReply(client->sock.get(), "200 OK", headers);
  }

  if (uri == "/notifyeof") {
    trace_processor_rpc_.NotifyEndOfFile();
    return HttpReply(client->sock.get(), "200 OK", headers);
  }

  if (uri == "/rawquery") {
    std::vector<uint8_t> response;
    trace_processor_rpc_.RawQuery(
        &response, reinterpret_cast<const uint8_t*>(body.data()), body.size());
    return HttpReply(client->sock.get(), "200 OK", headers, response.data(),
                     response.size());
  }

  return HttpReply(client->sock.get(), "404 Not Found", headers);
}

Httpd::Httpd() = default;
Httpd::~Httpd() = default;

void Httpd::Run(int port) {
  server_.reset(new Server(port));
  server_->Run();
}

}  // namespace trace_processor
}  // namespace perfetto
