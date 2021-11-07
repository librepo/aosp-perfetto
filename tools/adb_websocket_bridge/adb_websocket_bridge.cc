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

#include <stdint.h>

#include <map>
#include <memory>

#include "perfetto/ext/base/http/http_server.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/base/unix_task_runner.h"

namespace perfetto {
namespace {

constexpr int kWebsocketPort = 8037;
constexpr char kAdbAddr[] = "127.0.0.1:5037";

class AdbWebsocket : public base::HttpRequestHandler,
                     public base::UnixSocket::EventListener {
 public:
  void Main(int argc, char** argv);

  // base::HttpRequestHandler implementation.
  void OnHttpRequest(const base::HttpRequest&) override;
  void OnWebsocketMessage(const base::WebsocketMessage&) override;
  void OnHttpConnectionClosed(base::HttpServerConnection*) override;

  // base::UnixSocket::EventListener implementation.
  void OnNewIncomingConnection(base::UnixSocket*,
                               std::unique_ptr<base::UnixSocket>) override;
  void OnConnect(base::UnixSocket*, bool) override;
  void OnDisconnect(base::UnixSocket*) override;
  void OnDataAvailable(base::UnixSocket* self) override;

 private:
  base::HttpServerConnection* GetWebsocket(base::UnixSocket* adb_sock);

  base::UnixTaskRunner task_runner_;
  std::map<base::HttpServerConnection*, std::unique_ptr<base::UnixSocket>>
      conns_;
};

void AdbWebsocket::Main(int, char**) {
  base::HttpServer srv(&task_runner_, this);
  srv.AddAllowedOrigin("http://localhost:10000");
  srv.AddAllowedOrigin("http://127.0.0.1:10000");
  srv.AddAllowedOrigin("https://ui.perfetto.dev");

  srv.Start(kWebsocketPort);
  PERFETTO_LOG("[WS->ADB] Listening on port %d", kWebsocketPort);
  task_runner_.Run();
}

void AdbWebsocket::OnHttpRequest(const base::HttpRequest& req) {
  if (req.is_websocket_handshake) {
    // Connect blocking.
    auto sock_raw = base::UnixSocketRaw::CreateMayFail(base::SockFamily::kInet,
                                                       base::SockType::kStream);
    PERFETTO_LOG("[WS->ADB] New connection from \"%.*s\"",
                 static_cast<int>(req.origin.size()), req.origin.data());
    sock_raw.SetBlocking(true);
    if (!sock_raw.Connect(kAdbAddr)) {
      req.conn->SendResponseAndClose("503 Service Unavailable");
      return;
    }

    PERFETTO_LOG("[WS->ADB] Connected to %s", kAdbAddr);
    conns_[req.conn] = base::UnixSocket::AdoptConnected(
        sock_raw.ReleaseFd(), this, &task_runner_, base::SockFamily::kInet,
        base::SockType::kStream);

    req.conn->UpgradeToWebsocket(req);
    return;
  }
  req.conn->SendResponseAndClose("404 Not Found");
}

// Called when an inbound websocket message is received from the browser.
void AdbWebsocket::OnWebsocketMessage(const base::WebsocketMessage& msg) {
  auto it = conns_.find(msg.conn);
  PERFETTO_CHECK(it != conns_.end());
  // Pass through the websocket message onto the ADB TCP socket.
  base::UnixSocket& adb_sock = *it->second;
  adb_sock.Send(msg.data.data(), msg.data.size());
}

// Called when a TCP message is received from ADB.
void AdbWebsocket::OnDataAvailable(base::UnixSocket* adb_sock) {
  base::HttpServerConnection* websocket = GetWebsocket(adb_sock);
  PERFETTO_CHECK(websocket);

  char buf[4096];
  auto rsize = adb_sock->Receive(buf, sizeof(buf));
  if (rsize > 0) {
    websocket->SendWebsocketMessage(buf, static_cast<size_t>(rsize));
  } else if (rsize == 0) {
    // Connection closed.
    websocket->Close();
  }
}

// Called when the browser terminates the websocket connection.
void AdbWebsocket::OnHttpConnectionClosed(
    base::HttpServerConnection* websocket) {
  auto it = conns_.find(websocket);
  if (it == conns_.end())
    return;  // Can happen if ADB closed first.
  base::UnixSocket& adb_sock = *it->second;
  adb_sock.Shutdown(/*notify=*/true);
  conns_.erase(websocket);
}

void AdbWebsocket::OnDisconnect(base::UnixSocket* adb_sock) {
  base::HttpServerConnection* websocket = GetWebsocket(adb_sock);
  if (!websocket)
    return;
  websocket->Close();
  adb_sock->Shutdown(/*notify=*/true);
  conns_.erase(websocket);
}

base::HttpServerConnection* AdbWebsocket::GetWebsocket(
    base::UnixSocket* adb_sock) {
  for (const auto& it : conns_) {
    if (it.second.get() == adb_sock) {
      return it.first;
    }
  }
  return nullptr;
}

void AdbWebsocket::OnConnect(base::UnixSocket*, bool) {}
void AdbWebsocket::OnNewIncomingConnection(base::UnixSocket*,
                                           std::unique_ptr<base::UnixSocket>) {}

}  // namespace
}  // namespace perfetto

int main(int argc, char** argv) {
  perfetto::AdbWebsocket aws;
  aws.Main(argc, argv);
  return 0;
}
