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
#include <memory>

#include "perfetto/ext/base/thread_task_runner.h"
#include "perfetto/ext/base/unix_socket.h"
#include "src/base/test/test_task_runner.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace {

class TestEpollWatcher : public EpollPoller::Watcher {
 public:
  TestEpollWatcher() = default;
  ~TestEpollWatcher() override = default;
  void OnFdReadable(base::PlatformHandle fd) override { (void)fd; }
  void OnFdWritable(base::PlatformHandle fd) override { (void)fd; }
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

  TestEpollWatcher watcher_;
  std::unique_ptr<EpollPoller> epoll_poller_;
  std::unique_ptr<base::ThreadTaskRunner> poller_task_runner_;
};

TEST_F(EpollPollerTest, WatchUnwatchFd) {
  auto [sock1, sock2] = base::UnixSocketRaw::CreatePairPosix(
      base::SockFamily::kUnix, base::SockType::kStream);
  epoll_poller_->WatchForRead(sock1.fd());
  EXPECT_TRUE(epoll_poller_->is_watching_for_read(sock1.fd()));
}

}  // namespace
}  // namespace perfetto
