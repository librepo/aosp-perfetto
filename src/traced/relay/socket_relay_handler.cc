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

#include <fcntl.h>
#include <signal.h>
#include <sys/poll.h>
#include <algorithm>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

#include "perfetto/base/logging.h"
#include "perfetto/base/platform_handle.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/base/utils.h"

namespace perfetto {

FdPoller::Watcher::~Watcher() = default;

FdPoller::FdPoller(Watcher* watcher) : watcher_(watcher) {
  struct sigaction act {};
  act.sa_handler = SIG_IGN;
  int rc = PERFETTO_EINTR(sigaction(SIGPIPE, &act, nullptr));
  if (rc == -1) {
    PERFETTO_PLOG("Failed to ignore SIGPIPE");
  }
  WatchForRead(notify_fd_.fd());

  // This is done last in the ctor because WatchForRead() asserts using
  // |thread_checker_|.
  PERFETTO_DETACH_FROM_THREAD(thread_checker_);
}

void FdPoller::Poll() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  // Timeout of the epoll_wait() call.
  static constexpr int kPollTimeoutMs = 1000;

  // Note that this call can't be wrapped in PERFETTO_EINTR() because timeout
  // of epoll_wait() is also returned as EINTR.
  int num_fds =
      PERFETTO_EINTR(poll(&poll_fds_[0], poll_fds_.size(), kPollTimeoutMs));
  if (num_fds == -1 && base::IsAgain(errno))
    return;  // Poll again.
  PERFETTO_DCHECK(num_fds <= static_cast<int>(poll_fds_.size()));
  for (auto& event : poll_fds_) {
    if (!event.revents)  // This event isn't active.
      continue;

    // Check whether the poller needs to break the polling loop for updates.
    if (event.fd == notify_fd_.fd()) {
      notify_fd_.Clear();
      continue;
    }

    // Notify the callers on fd events.
    if (event.revents & POLLOUT) {
      watcher_->OnFdWritable(event.fd);
    } else if (event.revents & POLLIN) {
      watcher_->OnFdReadable(event.fd);
    } else {
      PERFETTO_DLOG("poll() returns events %d on fd %d", event.events,
                    event.fd);
    }  // Other events like POLLHUP or POLLERR are ignored.
  }
}

void FdPoller::Notify() {
  // Can be called from any thread.
  notify_fd_.Notify();
}

std::vector<pollfd>::iterator FdPoller::FindPollEvent(base::PlatformHandle fd) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  return std::find_if(poll_fds_.begin(), poll_fds_.end(),
                      [fd](const pollfd& item) { return fd == item.fd; });
}

void FdPoller::WatchFd(base::PlatformHandle fd, WatchEvents events) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  auto it = FindPollEvent(fd);
  if (it == poll_fds_.end()) {
    poll_fds_.push_back({fd, events, 0});
  } else {
    it->events |= events;
  }
}

void FdPoller::UnwatchFd(base::PlatformHandle fd, WatchEvents events) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  auto it = FindPollEvent(fd);
  PERFETTO_DCHECK(it != poll_fds_.end());
  it->events &= ~events;
  if (!it->events) {
    poll_fds_.erase(it);
  }
}

// static
SocketRelayHandler SocketRelayHandler::Create() {
  return SocketRelayHandler();
}

SocketRelayHandler::SocketRelayHandler() : epoll_poller_(this) {
  PERFETTO_DETACH_FROM_THREAD(io_thread_checker_);

  io_thread_ = std::thread([this]() { this->Run(); });
}

SocketRelayHandler::~SocketRelayHandler() {
  RunOnIOThread([this]() { this->exited_ = true; });
  io_thread_.join();
}

void SocketRelayHandler::AddSocketPair(
    std::unique_ptr<SocketPair> socket_pair) {
  if (!io_thread_checker_.CalledOnValidThread()) {
    // Called on the main thread, delegate to the IO thread.
    RunOnIOThread([this, p = std::move(socket_pair)]() mutable {
      this->AddSocketPair(std::move(p));
    });
    return;
  }

  PERFETTO_DCHECK_THREAD(io_thread_checker_);
  base::PlatformHandle fd1 = socket_pair->first.sock.fd(),
                       fd2 = socket_pair->second.sock.fd();
  auto* ptr = socket_pair.get();
  socket_pairs_.emplace_back(std::move(socket_pair));

  epoll_poller_.WatchForRead(fd1);
  epoll_poller_.WatchForRead(fd2);

  socket_pairs_by_fd_[fd1] = ptr;
  socket_pairs_by_fd_[fd2] = ptr;
}

void SocketRelayHandler::Run() {
  PERFETTO_DCHECK_THREAD(io_thread_checker_);

  while (!exited_) {
    epoll_poller_.Poll();

    decltype(pending_tasks_) pending_tasks;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      pending_tasks = std::move(pending_tasks_);
    }
    while (!pending_tasks.empty()) {
      auto task = std::move(pending_tasks.front());
      pending_tasks.pop_front();
      task();
    }
  }
}

void SocketRelayHandler::OnFdReadable(base::PlatformHandle fd) {
  PERFETTO_DCHECK_THREAD(io_thread_checker_);

  auto socket_pair = GetSocketPair(fd);
  if (!socket_pair)
    return;  // Already removed.
  auto [read_sock, write_sock] = *socket_pair;
  // Buffer some bytes.
  auto peer_fd = write_sock.sock.fd();
  while (read_sock.is_writable()) {
    auto rsize = read_sock.sock.Receive(read_sock.write_begin(),
                                        read_sock.write_size());
    if (rsize > 0) {
      read_sock.EnqueueData(static_cast<size_t>(rsize));
      continue;
    }

    if (rsize == 0 || (rsize == -1 && !base::IsAgain(errno))) {
      RemoveSocketPair(read_sock, write_sock);
    }

    // No data to read from the socket: continue watching for read.
    if (read_sock.has_data()) {
      if (!epoll_poller_.is_watching_for_write(peer_fd))
        epoll_poller_.WatchForWrite(peer_fd);
    }
    return;
  }
  // We are not bufferable: need to turn off EPOLLIN to avoid spinning.
  epoll_poller_.UnwatchForRead(fd);
  PERFETTO_DCHECK(read_sock.has_data());
  // Watching for EPOLLOUT will cause an OnFdWritable() event of
  // |write_sock|.
  if (!epoll_poller_.is_watching_for_write(peer_fd))
    epoll_poller_.WatchForWrite(peer_fd);
}

void SocketRelayHandler::OnFdWritable(base::PlatformHandle fd) {
  PERFETTO_DCHECK_THREAD(io_thread_checker_);

  auto socket_pair = GetSocketPair(fd);
  if (!socket_pair)
    return;  // Already removed.

  auto [write_sock, read_sock] = *socket_pair;
  // |writable| can be written to without blocking. Now we can transfer from the
  // buffer in |peer|.
  while (read_sock.has_data()) {
    auto wsize = write_sock.sock.Send(read_sock.data(), read_sock.data_size());
    if (wsize > 0) {
      read_sock.DequeueData(static_cast<size_t>(wsize));
      continue;
    }

    if (!base::IsAgain(errno)) {
      RemoveSocketPair(write_sock, read_sock);
    }
    // errno == EAGAIN and we still have data to send: continue watching for
    // read.
    return;
  }

  // We don't have buffered data to send. Disable watching for write.
  epoll_poller_.UnwatchForWrite(fd);
  auto peer_fd = read_sock.sock.fd();
  if (read_sock.has_capacity() && !epoll_poller_.is_watching_for_read(peer_fd))
    epoll_poller_.WatchForRead(peer_fd);
}

std::optional<std::pair<SocketWithBuffer&, SocketWithBuffer&>>
SocketRelayHandler::GetSocketPair(base::PlatformHandle fd) {
  PERFETTO_DCHECK_THREAD(io_thread_checker_);
  auto* socket_pair = socket_pairs_by_fd_.Find(fd);
  if (!socket_pair)
    return std::nullopt;

  PERFETTO_DCHECK(fd == (*socket_pair)->first.sock.fd() ||
                  fd == (*socket_pair)->second.sock.fd());

  SocketWithBuffer& sock = (*socket_pair)->first;
  SocketWithBuffer& peer = (*socket_pair)->second;
  if (fd == peer.sock.fd())
    std::swap(sock, peer);
  return std::tie(sock, peer);
}

void SocketRelayHandler::RemoveSocketPair(SocketWithBuffer& sock1,
                                          SocketWithBuffer& sock2) {
  PERFETTO_DCHECK_THREAD(io_thread_checker_);
  auto fd1 = sock1.sock.fd(), fd2 = sock2.sock.fd();
  epoll_poller_.UnwatchForAll(fd1);
  epoll_poller_.UnwatchForAll(fd2);

  auto* ptr1 = socket_pairs_by_fd_.Find(fd1);
  auto* ptr2 = socket_pairs_by_fd_.Find(fd2);
  PERFETTO_DCHECK(ptr1 && ptr2);
  PERFETTO_DCHECK(*ptr1 == *ptr2);

  auto* socket_pair_ptr = *ptr1;

  socket_pairs_by_fd_.Erase(fd1);
  socket_pairs_by_fd_.Erase(fd2);

  auto it =
      std::find_if(socket_pairs_.begin(), socket_pairs_.end(),
                   [socket_pair_ptr](const std::unique_ptr<SocketPair>& item) {
                     return item.get() == socket_pair_ptr;
                   });
  if (it != socket_pairs_.end())
    socket_pairs_.erase(it);
}

}  // namespace perfetto
