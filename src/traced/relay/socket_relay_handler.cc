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
#include <sys/epoll.h>
#include <mutex>
#include <utility>

#include "perfetto/base/logging.h"
#include "perfetto/base/platform_handle.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/base/utils.h"

namespace perfetto {

EpollPoller::Watcher::~Watcher() = default;

EpollPoller::EpollPoller(Watcher& watcher)
    : watcher_(watcher),
      epoll_fd_(PERFETTO_EINTR(epoll_create1(EPOLL_CLOEXEC))) {
  struct sigaction act {};
  act.sa_handler = SIG_IGN;
  int rc = PERFETTO_EINTR(sigaction(SIGPIPE, &act, nullptr));
  if (rc == -1) {
    PERFETTO_PLOG("Failed to ignore SIGPIPE");
  }
  WatchForRead(event_fd_.fd());

  // This is done last in the ctor because WatchForRead() asserts using
  // |thread_checker_|.
  PERFETTO_DETACH_FROM_THREAD(thread_checker_);
}

void EpollPoller::Poll() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  // TODO Needs to perform a timed wait; or this thread will be killed by the
  // watchdog.
  int num_fds =
      PERFETTO_EINTR(epoll_wait(epoll_fd_.get(), &epoll_events_[0],
                                static_cast<int>(epoll_events_.size()), -1));
  while (num_fds) {
    PERFETTO_DCHECK(num_fds <= static_cast<int>(epoll_events_.size()));
    bool notified = false;
    for (size_t i = 0; i < static_cast<size_t>(num_fds); i++) {
      const auto& event = epoll_events_[i];
      // Check whether the poller needs to break the polling loop for updates.
      if (event.data.fd == event_fd_.fd()) {
        notified = true;
        event_fd_.Clear();
        continue;
      }

      // Notify the callers on fd events.
      if (event.events & EPOLLOUT) {
        watcher_.OnFdWritable(event.data.fd);
      } else if (event.events & EPOLLIN) {
        watcher_.OnFdReadable(event.data.fd);
      }  // Other events like EPOLLHUP are ignored.
    }

    // If the poller is notified for updates, break the poller loop and let the
    // caller has a chance to perform the updates and then poll again.
    if (notified)
      return;
    // Poll again.
    num_fds =
        PERFETTO_EINTR(epoll_wait(epoll_fd_.get(), &epoll_events_[0],
                                  static_cast<int>(epoll_events_.size()), -1));
  }
}

void EpollPoller::Notify() {
  // Can be called from any thread.
  event_fd_.Notify();
}

void EpollPoller::WatchFd(base::PlatformHandle fd, uint32_t epoll_events) {
  PERFETTO_DCHECK_THREAD(thread_checker_);

  int epoll_op = 0;
  if (watched_fd_events_.find(fd) == watched_fd_events_.end()) {
    watched_fd_events_[fd] = 0;
    epoll_events_.push_back({});
    epoll_op = EPOLL_CTL_ADD;
  } else {
    epoll_op = EPOLL_CTL_MOD;
  }

  watched_fd_events_[fd] |= epoll_events;

  epoll_event event;
  event.events = watched_fd_events_[fd];
  event.data.fd = fd;
  if (PERFETTO_EINTR(epoll_ctl(epoll_fd_.get(), epoll_op, fd, &event)) == -1) {
    PERFETTO_PLOG("Failed to watch fd.");
  }
}

void EpollPoller::UnwatchFd(base::PlatformHandle fd, uint32_t epoll_events) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  auto it = watched_fd_events_.find(fd);
  PERFETTO_DCHECK(it != watched_fd_events_.end());

  it->second &= ~epoll_events;
  int epoll_op = 0;

  auto updated_events = it->second;
  if (!updated_events) {
    watched_fd_events_.erase(it);
    epoll_events_.pop_back();
    epoll_op = EPOLL_CTL_DEL;
  } else {
    epoll_op = EPOLL_CTL_MOD;
  }

  epoll_event event;
  event.events = updated_events;
  event.data.fd = fd;

  if (PERFETTO_EINTR(epoll_ctl(epoll_fd_.get(), epoll_op, fd, &event)) == -1) {
    PERFETTO_PLOG("Failed to unwatch fd.");
  }
}

// static
SocketRelayHandler SocketRelayHandler::Create() {
  return SocketRelayHandler();
}

SocketRelayHandler::SocketRelayHandler()
    : epoll_poller_(*this),
      task_runner_(base::ThreadTaskRunner::CreateAndStart("relay handler")) {
  PERFETTO_DETACH_FROM_THREAD(thread_checker_);

  task_runner()->PostTask([this]() { this->Run(); });
}

SocketRelayHandler::~SocketRelayHandler() = default;

void SocketRelayHandler::AddSocketPair(
    std::unique_ptr<SocketPair> socket_pair) {
  {
    // std::bind() doesn't support std:move() and we need to store the data to
    // move between threads in a data member.
    std::lock_guard<std::mutex> lock(mutex_);
    socket_pairs_to_add_.emplace_back(std::move(socket_pair));
  }
  task_runner_.PostTask(
      std::bind(&SocketRelayHandler::AddSocketPairImpl, this));
  epoll_poller_.Notify();
}

bool SocketRelayHandler::HasPendingTasks() {
  // FIXME We may be able to use event_fd_ for this and don't need to check if
  // the task runner has pending tasks. But this is more tricky to avoid
  // dropping the ball.
  return task_runner()->HasPendingTasks();
}

void SocketRelayHandler::Run() {
  PERFETTO_DCHECK_THREAD(thread_checker_);

  epoll_poller_.Poll();
  // The poller gets notified and returned. Poll again in a new task.
  task_runner_.PostTask([this]() { this->Run(); });
}

void SocketRelayHandler::AddSocketPairImpl() {
  PERFETTO_DCHECK_THREAD(thread_checker_);

  decltype(socket_pairs_to_add_) socket_pairs_to_add;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    socket_pairs_to_add = std::move(socket_pairs_to_add_);
  }

  for (auto& p : socket_pairs_to_add) {
    socket_pairs_.reserve(socket_pairs_to_add.size());
    base::PlatformHandle fd1 = p->first.sock.fd(), fd2 = p->second.sock.fd();
    auto* ptr = p.get();
    socket_pairs_.emplace_back(std::move(p));

    epoll_poller_.WatchForRead(fd1);
    epoll_poller_.WatchForRead(fd2);

    socket_pairs_by_fd_[fd1] = ptr;
    socket_pairs_by_fd_[fd2] = ptr;
  }
}

void SocketRelayHandler::OnFdReadable(base::PlatformHandle fd) {
  PERFETTO_DCHECK_THREAD(thread_checker_);

  auto [read_sock, write_sock] = GetSocketPair(fd);
  // Buffer some bytes.
  auto peer_fd = write_sock.sock.fd();
  while (read_sock.is_bufferable()) {
    auto rsize = read_sock.sock.Receive(read_sock.buffer_begin(),
                                        read_sock.buffer_size());
    if (rsize > 0) {
      read_sock.UpdateBufferedBytes(static_cast<size_t>(rsize));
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
  PERFETTO_DCHECK_THREAD(thread_checker_);

  auto [write_sock, read_sock] = GetSocketPair(fd);
  // |writable| can be written to without blocking. Now we can transfer from the
  // buffer in |peer|.
  while (read_sock.has_data()) {
    auto wsize =
        write_sock.sock.Send(read_sock.data_begin(), read_sock.data_size());
    if (wsize > 0) {
      read_sock.UpdateDrainedBytes(static_cast<size_t>(wsize));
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
  if (read_sock.is_bufferable() && !epoll_poller_.is_watching_for_read(peer_fd))
    epoll_poller_.WatchForRead(peer_fd);
  // TODO block SIGPIPE and handle EPIPE
}

std::tuple<SocketRelayHandler::SocketWithBuffer&,
           SocketRelayHandler::SocketWithBuffer&>
SocketRelayHandler::GetSocketPair(base::PlatformHandle fd) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  auto it = socket_pairs_by_fd_.find(fd);
  PERFETTO_DCHECK(it != socket_pairs_by_fd_.end());
  auto* socket_pair = it->second;
  PERFETTO_DCHECK(fd == socket_pair->first.sock.fd() ||
                  fd == socket_pair->second.sock.fd());

  SocketWithBuffer* sock = &socket_pair->first;
  SocketWithBuffer* peer = &socket_pair->second;
  if (fd == socket_pair->second.sock.fd())
    std::swap(sock, peer);
  return std::tie<SocketRelayHandler::SocketWithBuffer&,
                  SocketRelayHandler::SocketWithBuffer&>(*sock, *peer);
}

void SocketRelayHandler::RemoveSocketPair(
    SocketRelayHandler::SocketWithBuffer& sock1,
    SocketRelayHandler::SocketWithBuffer& sock2) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  auto disconnect_fn = [&](SocketWithBuffer& sock) {
    auto fd = sock.sock.fd();
    auto* socket_pair_ptr = socket_pairs_by_fd_[fd];
    auto it = std::find_if(
        socket_pairs_.begin(), socket_pairs_.end(),
        [socket_pair_ptr](const std::unique_ptr<SocketPair>& item) {
          return item.get() == socket_pair_ptr;
        });
    if (it != socket_pairs_.end())
      socket_pairs_.erase(it);
  };

  disconnect_fn(sock1);
  disconnect_fn(sock2);
}

}  // namespace perfetto
