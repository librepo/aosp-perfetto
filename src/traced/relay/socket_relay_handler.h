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

#ifndef SRC_TRACED_RELAY_SOCKET_RELAY_HANDLER_H_
#define SRC_TRACED_RELAY_SOCKET_RELAY_HANDLER_H_

#include <sys/epoll.h>
#include <unordered_map>
#include "perfetto/base/platform_handle.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/base/thread_task_runner.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/ipc/basic_types.h"

namespace perfetto {
namespace base {
class UnixSocketRaw;
class UnixTaskRunner;
}  // namespace base

class EpollPoller {
 public:
  class Watcher {
   public:
    virtual ~Watcher();
    virtual void OnFdReadable(base::PlatformHandle fd) = 0;
    virtual void OnFdWritable(base::PlatformHandle fd) = 0;
  };

  explicit EpollPoller(Watcher& watcher);

  inline void WatchForRead(base::PlatformHandle fd) { WatchFd(fd, EPOLLIN); }
  inline void WatchForWrite(base::PlatformHandle fd) { WatchFd(fd, EPOLLOUT); }
  inline void UnwatchForRead(base::PlatformHandle fd) {
    UnwatchFd(fd, EPOLLIN);
  }
  inline void UnwatchForWrite(base::PlatformHandle fd) {
    UnwatchFd(fd, EPOLLOUT);
  }
  inline void UnwatchForAll(base::PlatformHandle fd) {
    UnwatchFd(fd, EPOLLIN | EPOLLOUT);
  }
  inline bool is_watching_for_read(base::PlatformHandle fd) {
    auto it = watched_fd_events_.find(fd);
    return it != watched_fd_events_.end() && (it->second & EPOLLIN);
  }
  inline bool is_watching_for_write(base::PlatformHandle fd) {
    auto it = watched_fd_events_.find(fd);
    return it != watched_fd_events_.end() && (it->second & EPOLLOUT);
  }

  // Poll for all watched events previously added with WatchForRead() and
  // WatchForWrite().
  //
  // Must be called on poller thread.
  void Poll();

  // Notifies the poller for pending updates. Calling Notify() will unblock the
  // poller and make it return from Poll(). It is caller's responsibility to
  // call Poll() again once the updates are complete.
  //
  // This can be (and typically is) called from any thread.
  void Notify();

 private:
  void WatchFd(base::PlatformHandle fd, uint32_t epoll_events);
  void UnwatchFd(base::PlatformHandle fd, uint32_t epoll_events);

  base::ThreadChecker thread_checker_;
  Watcher& watcher_;
  base::EventFd event_fd_;
  base::ScopedPlatformHandle epoll_fd_;
  std::unordered_map<base::PlatformHandle, uint32_t> watched_fd_events_;
  std::vector<epoll_event> epoll_events_;
};

class SocketRelayHandler : public EpollPoller::Watcher {
 public:
  class SocketWithBuffer {
   public:
    constexpr static size_t kBuffSize = ipc::kIPCBufferSize;
    base::UnixSocketRaw sock;

    // TODO Make it a ring buffer.
    // Read/write to the buffer:
    // 0          rbegin              wbegin              buf.size()
    //            |<---buffered data----->|
    // |<-----------------buffer space--------------------------->|
    inline bool has_data() const { return rbegin < wbegin; }
    inline uint8_t* data_begin() { return &buf[rbegin]; }
    inline size_t data_size() { return wbegin - rbegin; }
    inline bool is_bufferable() const { return wbegin < buf.size(); }
    inline uint8_t* buffer_begin() { return &buf[wbegin]; }
    inline size_t buffer_size() { return buf.size() - wbegin; }

    void OnBufferAppended(size_t size) {
      PERFETTO_DCHECK(size <= buffer_size());
      wbegin += size;
    }
    void OnBufferDrained(size_t size) {
      PERFETTO_DCHECK(size <= data_size());
      if (size < data_size()) {
        rbegin += size;
        return;
      }
      rbegin = wbegin = 0;
    }

    SocketWithBuffer() = default;

    SocketWithBuffer(SocketWithBuffer&& other) = default;
    SocketWithBuffer& operator=(SocketWithBuffer&& other) = default;
    SocketWithBuffer(const SocketWithBuffer& other) = delete;
    SocketWithBuffer& operator=(const SocketWithBuffer& other) = delete;

   private:
    std::vector<uint8_t> buf = std::vector<uint8_t>(kBuffSize);
    size_t rbegin = 0, wbegin = 0;
  };
  using SocketPair = std::pair<SocketWithBuffer, SocketWithBuffer>;

  static SocketRelayHandler Create();

  SocketRelayHandler(const SocketRelayHandler&) = delete;
  SocketRelayHandler& operator=(const SocketRelayHandler&) = delete;
  ~SocketRelayHandler() override;

  void AddSocketPair(std::unique_ptr<SocketPair> socket_pair);

  void OnFdReadable(base::PlatformHandle fd) override;
  void OnFdWritable(base::PlatformHandle fd) override;

 private:
  std::map<base::PlatformHandle, SocketPair*> socket_pairs_by_fd_;
  std::vector<std::unique_ptr<SocketPair>> socket_pairs_;
  SocketRelayHandler();

  void Run();
  void RemoveSocketPair(SocketWithBuffer&, SocketWithBuffer&);

  std::optional<std::tuple<SocketWithBuffer&, SocketWithBuffer&>> GetSocketPair(
      base::PlatformHandle fd);
  void AddSocketPairImpl();
  inline base::TaskRunner* task_runner() { return task_runner_.get(); }

  EpollPoller epoll_poller_;

  base::ThreadChecker thread_checker_;
  base::ThreadTaskRunner task_runner_;

  //--------------- Member data with multi-thread access ------------------
  std::mutex mutex_;
  std::vector<std::unique_ptr<SocketPair>> socket_pairs_to_add_;
};

}  // namespace perfetto
#endif  // SRC_TRACED_RELAY_SOCKET_RELAY_HANDLER_H_
