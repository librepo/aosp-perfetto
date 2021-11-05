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

#include "perfetto/ext/base/http/http_server.h"

#include <initializer_list>
#include <string>

#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/unix_socket.h"
#include "src/base/test/test_task_runner.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace base {
namespace {

using testing::_;
using testing::Invoke;
using testing::InvokeWithoutArgs;
using testing::NiceMock;

constexpr int kTestPort = 5127;  // Chosen with a fair dice roll.

class MockHttpHandler : public HttpRequestHandler {
 public:
  MOCK_METHOD1(OnHttpRequest, void(const HttpRequest&));
  MOCK_METHOD1(OnWebsocketMessage, void(const WebsocketMessage&));
  MOCK_METHOD1(OnWebsocketClose, void(HttpServerConnection*));
};

class HttpCli : public UnixSocket::EventListener {
 public:
  MOCK_METHOD2(OnConnect, void(UnixSocket*, bool /*connected*/));

  explicit HttpCli(TestTaskRunner* ttr) : task_runner_(ttr) {
    static int counter = 0;
    id_ = std::to_string(counter++);
    sock = UnixSocket::Connect("127.0.0.1:" + std::to_string(kTestPort), this,
                               ttr, SockFamily::kInet, SockType::kStream);

    auto checkpoint = ttr->CreateCheckpoint("connect_" + id_);
    disconnect_checkpoint_ = ttr->CreateCheckpoint("disconnect_" + id_);
    EXPECT_CALL(*this, OnConnect(_, true))
        .WillOnce(InvokeWithoutArgs(checkpoint));
    ttr->RunUntilCheckpoint("connect_" + id_);
  }

  void SendHttpReq(std::initializer_list<std::string> headers,
                   const std::string& body = "") {
    for (auto& header : headers)
      sock->SendStr(header + "\r\n");
    if (!body.empty())
      sock->SendStr("Content-Length: " + std::to_string(body.size()) + "\r\n");
    sock->SendStr("\r\n");
    sock->SendStr(body);
  }

  void WaitForDisconnect() {
    task_runner_->RunUntilCheckpoint("disconnect_" + id_);
  }

  std::string WaitForRx(size_t num_bytes) {
    static int n = 0;
    rx_checkpoint_threshold_ = num_bytes;
    auto name = "rx_" + std::to_string(n++) + "_" + std::to_string(num_bytes);
    rx_checkpoint_ = task_runner_->CreateCheckpoint(name);
    task_runner_->RunUntilCheckpoint(name);
    rx_checkpoint_threshold_ = 0;
    rx_checkpoint_ = nullptr;
    return rxbuf;
  }

  void OnDataAvailable(UnixSocket*) {
    rxbuf += sock->ReceiveString();
    if (rxbuf.size() >= rx_checkpoint_threshold_ && rx_checkpoint_)
      rx_checkpoint_();
  }

  void OnDisconnect(UnixSocket*) override { disconnect_checkpoint_(); }
  void OnNewIncomingConnection(UnixSocket*,
                               std::unique_ptr<UnixSocket>) override {}

  std::string id_;
  TestTaskRunner* task_runner_;
  std::function<void()> disconnect_checkpoint_;
  std::function<void()> rx_checkpoint_;
  size_t rx_checkpoint_threshold_ = 0;
  std::unique_ptr<UnixSocket> sock;
  std::string rxbuf;
};

class HttpServerTest : public ::testing::Test {
 public:
  HttpServerTest() : srv_(&task_runner_, &handler_) { srv_.Start(kTestPort); }

  TestTaskRunner task_runner_;
  MockHttpHandler handler_;
  HttpServer srv_;
};

TEST_F(HttpServerTest, GET) {
  for (int i = 0; i < 3; i++) {
    HttpCli cli(&task_runner_);
    EXPECT_CALL(handler_, OnHttpRequest(_))
        .WillOnce(Invoke([&](const HttpRequest& req) {
          EXPECT_EQ(req.uri.ToStdString(), "/foo/bar");
          EXPECT_EQ(req.method.ToStdString(), "GET");
          EXPECT_EQ(req.origin.ToStdString(), "https://example.com");
          EXPECT_EQ("42",
                    req.GetHeader("X-header").value_or("N/A").ToStdString());
          EXPECT_EQ("foo",
                    req.GetHeader("X-header2").value_or("N/A").ToStdString());
          EXPECT_FALSE(req.is_websocket_handshake);
          req.conn->SendResponseAndClose("200 OK", {}, "<html>", 6);
        }));

    cli.SendHttpReq(
        {
            "GET /foo/bar HTTP/1.1",        //
            "Origin: https://example.com",  //
            "X-header: 42",                 //
            "X-header2: foo",               //
        },
        "");
    cli.WaitForDisconnect();
    EXPECT_EQ(cli.rxbuf, "HTTP/1.1 200 OK\r\nContent-Length: 6\r\n\r\n<html>");
  }
}

TEST_F(HttpServerTest, GET_404) {
  HttpCli cli(&task_runner_);
  EXPECT_CALL(handler_, OnHttpRequest(_))
      .WillOnce(Invoke([&](const HttpRequest& req) {
        EXPECT_EQ(req.uri.ToStdString(), "/404");
        EXPECT_EQ(req.method.ToStdString(), "GET");
        req.conn->SendResponseAndClose("404 Not Found");
      }));
  cli.SendHttpReq({"GET /404 HTTP/1.1"}, "");
  cli.WaitForDisconnect();
  EXPECT_EQ(cli.rxbuf, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n");
}

TEST_F(HttpServerTest, POST) {
  HttpCli cli(&task_runner_);

  EXPECT_CALL(handler_, OnHttpRequest(_))
      .WillOnce(Invoke([&](const HttpRequest& req) {
        EXPECT_EQ(req.uri.ToStdString(), "/rpc");
        EXPECT_EQ(req.method.ToStdString(), "POST");
        EXPECT_EQ(req.origin.ToStdString(), "https://example.com");
        EXPECT_EQ("foo", req.GetHeader("X-1").value_or("N/A").ToStdString());
        EXPECT_EQ(req.body.ToStdString(), "the\r\npost\nbody\r\n\r\n");
      }));

  cli.SendHttpReq(
      {"POST /rpc HTTP/1.1", "Origin: https://example.com", "X-1: foo"},
      "the\r\npost\nbody\r\n\r\n");
  cli.WaitForDisconnect();
}

TEST_F(HttpServerTest, POST_Keepalive) {
  HttpCli cli(&task_runner_);

  static const int kNumRequests = 3;
  auto all_done = task_runner_.CreateCheckpoint("all_done");
  int req_num = 0;
  EXPECT_CALL(handler_, OnHttpRequest(_))
      .Times(3)
      .WillRepeatedly(Invoke([&](const HttpRequest& req) {
        EXPECT_EQ(req.uri.ToStdString(), "/" + std::to_string(req_num));
        EXPECT_EQ(req.method.ToStdString(), "POST");
        EXPECT_EQ(req.body.ToStdString(), "body" + std::to_string(req_num));
        if (++req_num == kNumRequests)
          all_done();
      }));

  for (int i = 0; i < kNumRequests; i++) {
    auto i_str = std::to_string(i);
    cli.SendHttpReq({"POST /" + i_str + " HTTP/1.1", "Connection: keep-alive"},
                    "body" + i_str);
  }
  task_runner_.RunUntilCheckpoint("all_done");
}

TEST_F(HttpServerTest, Websocket) {
  for (int rep = 0; rep < 3; rep++) {
    HttpCli cli(&task_runner_);
    EXPECT_CALL(handler_, OnHttpRequest(_))
        .WillOnce(Invoke([&](const HttpRequest& req) {
          EXPECT_EQ(req.uri.ToStdString(), "/websocket");
          EXPECT_EQ(req.method.ToStdString(), "GET");
          EXPECT_EQ(req.origin.ToStdString(), "http://websocket.com");
          EXPECT_TRUE(req.is_websocket_handshake);
          req.conn->UpgradeToWebsocket(req);
        }));

    cli.SendHttpReq({
        "GET /websocket HTTP/1.1",                      //
        "Origin: http://websocket.com",                 //
        "Connection: upgrade",                          //
        "Upgrade: websocket",                           //
        "Sec-WebSocket-Version: 13",                    //
        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==",  //
    });
    cli.WaitForRx(100);
    EXPECT_EQ(cli.rxbuf,
              "HTTP/1.1 101 Switching Protocols\r\n"
              "Upgrade: websocket\r\n"
              "Connection: Upgrade\r\n"
              "Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n"
              "\r\n");

    for (int i = 0; i < 3; i++) {
      EXPECT_CALL(handler_, OnWebsocketMessage(_))
          .WillOnce(Invoke([i](const WebsocketMessage& msg) {
            EXPECT_EQ(msg.payload_fragment.ToStdString(), "test message");
            StackString<6> resp("PONG%d", i);
            msg.conn->SendWebsocketMessage(resp.c_str(), resp.len());
          }));

      // A frame from a real tcpdump capture:
      //   1... .... = Fin: True
      //   .000 .... = Reserved: 0x0
      //   .... 0001 = Opcode: Text (1)
      //   1... .... = Mask: True
      //   .000 1100 = Payload length: 12
      //   Masking-Key: e17e8eb9
      //   Masked payload: "test message"
      cli.rxbuf.clear();
      cli.sock->SendStr(
          "\x81\x8c\xe1\x7e\x8e\xb9\x95\x1b\xfd\xcd\xc1\x13\xeb\xca\x92\x1f\xe9"
          "\xdc");
      cli.WaitForRx(2 + 5);
      EXPECT_EQ("\x82\x05PONG" + std::to_string(i), cli.rxbuf);
    }

    cli.sock->Shutdown(/*notify=*/false);
    auto checkpoint_name = "ws_close_" + std::to_string(rep);
    auto ws_close = task_runner_.CreateCheckpoint(checkpoint_name);
    EXPECT_CALL(handler_, OnWebsocketClose(_))
        .WillOnce(InvokeWithoutArgs(ws_close));
    task_runner_.RunUntilCheckpoint(checkpoint_name);
  }
}

}  // namespace
}  // namespace base
}  // namespace perfetto
