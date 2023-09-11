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
#include <asm-generic/socket.h>
#include <sys/socket.h>
#include <memory>

#include "perfetto/base/platform_handle.h"
#include "perfetto/ext/base/thread_task_runner.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/base/utils.h"
#include "src/base/test/test_task_runner.h"
#include "test/gtest_and_gmock.h"

using testing::InvokeWithoutArgs;
using testing::Return;

namespace perfetto {
namespace {

class TestEpollWatcher : public EpollPoller::Watcher {
 public:
  TestEpollWatcher() = default;
  ~TestEpollWatcher() override = default;

  MOCK_METHOD(void, OnFdReadable, (base::PlatformHandle), (override));
  MOCK_METHOD(void, OnFdWritable, (base::PlatformHandle), (override));
};

class EpollPollerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    epoll_poller_ = std::make_unique<EpollPoller>(watcher_);
    poller_task_runner_ = std::make_unique<base::ThreadTaskRunner>(
        base::ThreadTaskRunner::CreateAndStart("EpollPollerTest"));
  }

  void TearDown() override {
    poller_task_runner_ = nullptr;
    epoll_poller_ = nullptr;
  }

  void CreateSockets() {
    auto [client, server] = base::UnixSocketRaw::CreatePairPosix(
        base::SockFamily::kUnix, base::SockType::kStream);
    client.SetBlocking(false);
    server.SetBlocking(false);

    client_socks_.push_back(std::move(client));
    server_socks_.push_back(std::move(server));
  }

  TestEpollWatcher watcher_;
  std::unique_ptr<EpollPoller> epoll_poller_;

  std::vector<base::UnixSocketRaw> client_socks_;
  std::vector<base::UnixSocketRaw> server_socks_;

  std::unique_ptr<base::ThreadTaskRunner> poller_task_runner_;
};

// Tests watch/unwatch of read/write events of the poller.
TEST_F(EpollPollerTest, WatchUnwatchFd) {
  CreateSockets();
  auto fd = client_socks_[0].fd();
  epoll_poller_->WatchForRead(fd);
  EXPECT_TRUE(epoll_poller_->is_watching_for_read(fd));
  epoll_poller_->WatchForWrite(fd);
  EXPECT_TRUE(epoll_poller_->is_watching_for_read(fd));
  EXPECT_TRUE(epoll_poller_->is_watching_for_write(fd));
  epoll_poller_->UnwatchForRead(fd);
  EXPECT_FALSE(epoll_poller_->is_watching_for_read(fd));
  EXPECT_TRUE(epoll_poller_->is_watching_for_write(fd));
  epoll_poller_->UnwatchForAll(fd);
  EXPECT_FALSE(epoll_poller_->is_watching_for_read(fd));
  EXPECT_FALSE(epoll_poller_->is_watching_for_write(fd));
}

// Tests the watcher OnFdReadable() callback from the poller.
TEST_F(EpollPollerTest, WatcherReadCallback) {
  CreateSockets();
  auto fd = server_socks_[0].fd();
  poller_task_runner_->PostTaskAndWaitForTesting(
      [&]() { epoll_poller_->WatchForRead(fd); });

  auto& client = client_socks_[0];
  uint32_t val = 0;
  auto rc =
      PERFETTO_EINTR(client.Send(&val, 1));  // Send 1 byte over the socket.
  EXPECT_EQ(rc, 1);

  // Unblock the poller so we don't need to wait until timeout.
  epoll_poller_->Notify();

  poller_task_runner_->PostTaskAndWaitForTesting([&]() {
    EXPECT_CALL(watcher_, OnFdReadable(fd)).WillOnce(InvokeWithoutArgs([&]() {
      uint32_t received_val = 0;
      auto rc = PERFETTO_EINTR(server_socks_[0].Receive(&received_val, 1));
      EXPECT_EQ(1, rc);
    }));
    epoll_poller_->Poll();
  });

  // Unblock the poller so we don't need to wait until timeout.
  epoll_poller_->Notify();
  poller_task_runner_->PostTaskAndWaitForTesting([&]() {
    EXPECT_CALL(watcher_, OnFdReadable(fd)).Times(0);
    epoll_poller_->Poll();
  });
}

// Tests the watcher OnFdWritable() callback from the poller.
TEST_F(EpollPollerTest, WatcherWriteCallback) {
  CreateSockets();
  auto& client = client_socks_[0];
  auto fd = client.fd();
  poller_task_runner_->PostTaskAndWaitForTesting(
      [&]() { epoll_poller_->WatchForWrite(fd); });

  // The write callback will be called if the send buffer isn't full.
  epoll_poller_->Notify();
  poller_task_runner_->PostTaskAndWaitForTesting([&]() {
    EXPECT_CALL(watcher_, OnFdWritable(fd)).WillOnce(InvokeWithoutArgs([&]() {
      // Unwatch for write to avoid spinning.
      epoll_poller_->UnwatchForWrite(fd);
    }));
    epoll_poller_->Poll();
  });

  // Watch for write again.
  poller_task_runner_->PostTaskAndWaitForTesting(
      [&]() { epoll_poller_->WatchForWrite(fd); });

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
  epoll_poller_->Notify();
  poller_task_runner_->PostTaskAndWaitForTesting([&]() {
    EXPECT_TRUE(epoll_poller_->is_watching_for_write(fd));
    EXPECT_CALL(watcher_, OnFdWritable(fd)).Times(0);
    epoll_poller_->Poll();
  });

  // Let's consume the socket buffer to make the socket writable.
  auto& server = server_socks_[0];
  for (auto i = 0u; i < bytes_sent; i++) {
    rc = PERFETTO_EINTR(server.Receive(&val, 1));
    EXPECT_EQ(rc, 1);
  }

  epoll_poller_->Notify();
  poller_task_runner_->PostTaskAndWaitForTesting([&]() {
    EXPECT_CALL(watcher_, OnFdWritable(fd)).WillOnce(InvokeWithoutArgs([&]() {
      EXPECT_TRUE(epoll_poller_->is_watching_for_write(fd));
      // Unwatch for write to avoid spinning.
      epoll_poller_->UnwatchForWrite(fd);
    }));
    epoll_poller_->Poll();
  });
}

}  // namespace
}  // namespace perfetto
