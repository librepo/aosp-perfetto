/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/traced/relay/relay_service.h"

#include <memory>

#include "perfetto/ext/base/unix_socket.h"
#include "protos/perfetto/ipc/wire_protocol.gen.h"
#include "src/base/test/test_task_runner.h"
#include "src/ipc/buffered_frame_deserializer.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace {

using ::testing::_;
using ::testing::Invoke;

class TestEventListener : public base::UnixSocket::EventListener {
 public:
  MOCK_METHOD(void, OnDataAvailable, (base::UnixSocket*), (override));
  MOCK_METHOD(void, OnConnect, (base::UnixSocket*, bool), (override));
  MOCK_METHOD(void, OnNewIncomingConnection, (base::UnixSocket*));

  void OnNewIncomingConnection(
      base::UnixSocket*,
      std::unique_ptr<base::UnixSocket> new_connection) override {
    // Need to keep |new_connection| alive.
    client_connection = std::move(new_connection);
    OnNewIncomingConnection(client_connection.get());
  }

  std::unique_ptr<base::UnixSocket> client_connection;
};

class RelayServiceTest : public ::testing::Test {
 protected:
  void SetUp() override {
    relay_service_ = std::make_unique<RelayService>(&task_runner_);
  }

  void TearDown() override { relay_service_ = nullptr; }

  base::TestTaskRunner task_runner_;
  std::unique_ptr<RelayService> relay_service_;
};

TEST_F(RelayServiceTest, SetPeerIdentity) {
  // Set up a server UnixSocket to find an unused TCP port.
  TestEventListener event_listener;
  auto srv = base::UnixSocket::Listen("127.0.0.1:0", &event_listener,
                                      &task_runner_, base::SockFamily::kInet,
                                      base::SockType::kStream);
  ASSERT_TRUE(srv->is_listening());
  auto tcp_sock_name = srv->GetSockAddr();
  auto* unix_sock_name =
      "@producer.sock";  // Use abstract unix socket for server socket.

  auto started = relay_service_->Start(unix_sock_name, tcp_sock_name.c_str());
  EXPECT_TRUE(started);

  TestEventListener client_listener;
  auto producer = base::UnixSocket::Connect(
      unix_sock_name, &client_listener, &task_runner_, base::SockFamily::kUnix,
      base::SockType::kStream);
  auto producer_connected = task_runner_.CreateCheckpoint("producer_connected");
  EXPECT_CALL(client_listener, OnConnect(_, _))
      .WillOnce(Invoke([&](base::UnixSocket* s, bool conn) {
        EXPECT_TRUE(conn);
        EXPECT_EQ(s, producer.get());
        producer_connected();
      }));
  task_runner_.RunUntilCheckpoint("producer_connected");

  base::UnixSocket* client_connection = nullptr;
  auto client_connected = task_runner_.CreateCheckpoint("client_connected");
  EXPECT_CALL(event_listener, OnNewIncomingConnection(_))
      .WillOnce(Invoke([&](base::UnixSocket* client) {
        client_connection = client;
        client_connected();
      }));
  task_runner_.RunUntilCheckpoint("client_connected");

  auto peer_identity_recv = task_runner_.CreateCheckpoint("peer_identity_recv");
  ipc::BufferedFrameDeserializer deserializer;
  EXPECT_CALL(event_listener, OnDataAvailable(_))
      .WillRepeatedly(Invoke([&](base::UnixSocket* s) {
        auto buf = deserializer.BeginReceive();
        auto rsize = s->Receive(buf.data, buf.size);
        EXPECT_TRUE(deserializer.EndReceive(rsize));

        while (auto frame = deserializer.PopNextFrame()) {
          if (!frame->has_set_peer_identity())
            continue;

          const auto& set_peer_identity = frame->set_peer_identity();
          EXPECT_EQ(set_peer_identity.pid(), getpid());
          EXPECT_EQ(set_peer_identity.uid(), static_cast<int32_t>(geteuid()));
          peer_identity_recv();
        }
      }));
  task_runner_.RunUntilCheckpoint("peer_identity_recv");
}

}  // namespace
}  // namespace perfetto
