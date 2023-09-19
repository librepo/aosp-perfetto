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

#include "src/traced/relay/socket_relay_handler.h"

#include <chrono>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <thread>

#include "perfetto/base/platform_handle.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/base/utils.h"
#include "test/gtest_and_gmock.h"

using testing::InvokeWithoutArgs;
using testing::Return;

namespace perfetto {
namespace {

class TestFdWatcher : public FdPoller::Watcher {
 public:
  TestFdWatcher() = default;
  ~TestFdWatcher() override = default;

  MOCK_METHOD(void, OnFdReadable, (base::PlatformHandle), (override));
  MOCK_METHOD(void, OnFdWritable, (base::PlatformHandle), (override));
};

class FdPollerTest : public ::testing::Test {
 protected:
  void SetUp() override { fd_poller_ = std::make_unique<FdPoller>(&watcher_); }
  void TearDown() override { fd_poller_ = nullptr; }

  void CreateSockets() {
    auto [client, server] = base::UnixSocketRaw::CreatePairPosix(
        base::SockFamily::kUnix, base::SockType::kStream);
    client.SetBlocking(false);
    server.SetBlocking(false);

    client_socks_.push_back(std::move(client));
    server_socks_.push_back(std::move(server));
  }

  TestFdWatcher watcher_;
  std::unique_ptr<FdPoller> fd_poller_;

  std::vector<base::UnixSocketRaw> client_socks_;
  std::vector<base::UnixSocketRaw> server_socks_;
};

// Tests the watcher OnFdReadable() callback from the poller.
TEST_F(FdPollerTest, WatcherReadCallback) {
  CreateSockets();
  auto fd = server_socks_[0].fd();
  fd_poller_->WatchForRead(fd);

  auto& client = client_socks_[0];
  uint32_t val = 0;
  auto rc =
      PERFETTO_EINTR(client.Send(&val, 1));  // Send 1 byte over the socket.
  EXPECT_EQ(rc, 1);

  EXPECT_CALL(watcher_, OnFdReadable(fd)).WillOnce(InvokeWithoutArgs([&]() {
    uint32_t received_val = 0;
    auto rc = PERFETTO_EINTR(server_socks_[0].Receive(&received_val, 1));
    EXPECT_EQ(1, rc);
  }));
  fd_poller_->Poll();

  // Unblock the poller so we don't need to wait until timeout.
  fd_poller_->Notify();
  EXPECT_CALL(watcher_, OnFdReadable(fd)).Times(0);
  fd_poller_->Poll();
}

// Tests the watcher OnFdWritable() callback from the poller.
TEST_F(FdPollerTest, WatcherWriteCallback) {
  CreateSockets();
  auto& client = client_socks_[0];
  auto fd = client.fd();
  fd_poller_->WatchForWrite(fd);

  EXPECT_CALL(watcher_, OnFdWritable(fd)).WillOnce(InvokeWithoutArgs([&]() {
    // Unwatch for write to avoid spinning.
    fd_poller_->UnwatchForWrite(fd);
  }));
  fd_poller_->Poll();

  // Watch for write again.
  fd_poller_->WatchForWrite(fd);

  // Let's fill the kernel socket send buffer.
  uint32_t val = 0;
  uint32_t bytes_sent = 0;
  ssize_t rc = 0;
  do {
    rc = PERFETTO_EINTR(client.Send(&val, 1));  // Send 1 byte over the socket.
    if (rc > 0)
      bytes_sent += rc;
  } while (rc > 0);
  // We should see EAGAIN in the last socket send.
  EXPECT_TRUE(base::IsAgain(errno));

  // The write callback won't be called when the socket send buffer is full.
  fd_poller_->Notify();
  EXPECT_CALL(watcher_, OnFdWritable(fd)).Times(0);
  fd_poller_->Poll();

  // Let's consume the socket buffer to make the socket writable. Consuming 1
  // byte doesn't necessarily trigger the write callback so we drain the socket
  // write buffer.
  auto& server = server_socks_[0];
  for (auto i = 0u; i < bytes_sent; i++) {
    rc = PERFETTO_EINTR(server.Receive(&val, 1));
    EXPECT_EQ(rc, 1);
  }

  fd_poller_->Notify();
  EXPECT_CALL(watcher_, OnFdWritable(fd)).WillOnce(InvokeWithoutArgs([&]() {
    // Unwatch for write to avoid spinning.
    fd_poller_->UnwatchForWrite(fd);
  }));
  fd_poller_->Poll();
}

TEST(SocketWithBufferTest, EnqueueDequeue) {
  SocketWithBuffer socket_with_buffer;
  // No data initially.
  EXPECT_EQ(0u, socket_with_buffer.data_size());

  // Has room for writing some bytes into.
  std::string data = "12345678901234567890";
  EXPECT_GT(socket_with_buffer.available_bytes(), data.size());

  memcpy(socket_with_buffer.buffer(), data.data(), data.size());
  socket_with_buffer.EnqueueData(data.size());
  EXPECT_EQ(data.size(), socket_with_buffer.data_size());

  // Dequeue some bytes.
  socket_with_buffer.DequeueData(5);
  EXPECT_EQ(socket_with_buffer.data_size(), data.size() - 5);
  std::string buffered_data(reinterpret_cast<char*>(socket_with_buffer.data()),
                            socket_with_buffer.data_size());
  EXPECT_EQ(buffered_data, "678901234567890");
}

class SocketRelayHandlerTest : public ::testing::Test {
 protected:
  using RawSocketPair = std::pair<base::UnixSocketRaw, base::UnixSocketRaw>;

  void SetUp() override {
    socket_relay_handler_ = std::make_unique<SocketRelayHandler>();
  }
  void TearDown() override { socket_relay_handler_ = nullptr; }

  void SetUpEndToEndSockets() {
    // Creates 2 SocketPairs:
    // sock1 <-> sock2 <-> SocketRelayHandler <-> sock3 <-> sock4.
    // sock2 and sock3 are transferred to the SocketRelayHandler.
    // We test by reading and writing bidirectionally using sock1 and sock4.
    auto [sock1, sock2] = base::UnixSocketRaw::CreatePairPosix(
        base::SockFamily::kUnix, base::SockType::kStream);
    sock2.SetBlocking(false);

    auto [sock3, sock4] = base::UnixSocketRaw::CreatePairPosix(
        base::SockFamily::kUnix, base::SockType::kStream);
    sock3.SetBlocking(false);

    auto socket_pair = std::make_unique<SocketPair>();
    socket_pair->first.sock = std::move(sock2);
    socket_pair->second.sock = std::move(sock3);

    socket_relay_handler_->AddSocketPair(std::move(socket_pair));

    RawSocketPair endpoint_sockets;
    endpoint_sockets.first = std::move(sock1);
    endpoint_sockets.second = std::move(sock4);
    test_endpoint_sockets_.push_back(std::move(endpoint_sockets));
  }

  std::unique_ptr<SocketRelayHandler> socket_relay_handler_;
  std::vector<RawSocketPair> test_endpoint_sockets_;
};

TEST_F(SocketRelayHandlerTest, OneConnection) {
  SetUpEndToEndSockets();
  std::minstd_rand0 rng(1001);

  auto& [endpoint1, endpoint2] = test_endpoint_sockets_[0];

  for (int i = 0; i < 100; i++) {
    base::StackString<255> request("Hello %lu from guest.", rng());
    base::StackString<255> response("Hello %lu from host. ", rng());

    endpoint1.Send(request.c_str(), request.len());
    std::string received_request(request.len(), '0');
    endpoint2.Receive(received_request.data(), received_request.size());
    EXPECT_EQ(request.ToStdString(), received_request);

    endpoint2.Send(response.c_str(), response.len());
    std::string received_response(response.len(), '0');
    endpoint1.Receive(received_response.data(), received_response.size());
    EXPECT_EQ(response.ToStdString(), received_response);
  }
}

// Create multiple connections to test multiplexed IO in SocketRelayHandler.
TEST_F(SocketRelayHandlerTest, ConcurrentConnections) {
  static constexpr size_t kNumThreads = 20;
  // Set up the sockets and RNG for 20 threads.
  std::vector<std::minstd_rand0> rngs;
  for (size_t i = 0; i < kNumThreads; i++) {
    SetUpEndToEndSockets();
    rngs.push_back(std::minstd_rand0(i));
  }

  // Create the threads for sending and receiving data through the
  // SocketRelayHandler.
  std::vector<std::thread> threads;
  for (size_t i = 0; i < kNumThreads; i++) {
    auto rng = rngs[i];

    auto thread_func = [this, i, rng]() mutable {
      // Each thread sends/receives 100 requests and responses.
      static constexpr size_t kNumReqResp = 100;

      for (size_t j = 0; j < kNumReqResp; j++) {
        auto& [endpoint1, endpoint2] = test_endpoint_sockets_[i];

        base::StackString<255> request("Hello %lu from guest.", rng());
        base::StackString<255> response("Hello %lu from host. ", rng());

        endpoint1.Send(request.c_str(), request.len());
        std::string received_request(request.len(), '0');
        endpoint2.Receive(received_request.data(), received_request.size());
        EXPECT_EQ(request.ToStdString(), received_request);

        std::this_thread::yield();

        endpoint2.Send(response.c_str(), response.len());
        std::string received_response(response.len(), '0');
        endpoint1.Receive(received_response.data(), received_response.size());
        EXPECT_EQ(response.ToStdString(), received_response);

        // Add some randomness to timing.
        std::this_thread::sleep_for(std::chrono::microseconds(rng() % 100));
      }
    };

    threads.emplace_back(std::move(thread_func));
  }

  for (auto& thread : threads) {
    thread.join();
  }
}

}  // namespace
}  // namespace perfetto
