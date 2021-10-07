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

#ifndef SRC_BASE_LOG_RING_BUFFER_H_
#define SRC_BASE_LOG_RING_BUFFER_H_

#include <stddef.h>

#include <array>
#include <atomic>
#include <limits>

#include "perfetto/base/compiler.h"
#include "perfetto/ext/base/string_view.h"

namespace perfetto {
namespace base {

// Defined out of line because a static constexpr requires static storage if
// ODR-used, not worth adding a .cc file just for tests.
constexpr size_t kLogRingBufSize = 1024;

// A static non-allocating ring-buffer to hold the most recent log events.
// This class is really an implementation detail of logging.cc. The only reason
// why is fully defined in a dedicated header is for allowing unittesting,
// without leaking extra headers into logging.h (which is a high-fanout header).
// This is used to report the last logs in a crash report when a CHECK/FATAL
// is encountered.
// This class has just an Append() method to insert events into the buffer and
// a Read() to read the events in FIFO order.
// The Read() is non-destructive and makes an effort to avoid returning a
// truncated event in case of wrapping (it starts from the first non-truncated
// event).
//
// Thread safety considerations:
// - The Append() method can be called concurrently by several threads, unless
//   there are so many concurrent threads that SUM(logs.size) > kLogRingBufSize.
//   In that case some events will contain a mix of strings but the behavior of
//   futher Append() and Read() will still be well-defined.
// - The Read() method is not thread safe and shouldn't be called
//   concurrently with an Append(). In practice if that happens the only effect
//   is that the last N events (N number of concurrent threads appending) might
//   be incomplete.
//
// See logging_unittest.cc for tests.
class LogRingBuffer {
 public:
  LogRingBuffer() = default;
  LogRingBuffer(const LogRingBuffer&) = delete;
  LogRingBuffer& operator=(const LogRingBuffer&) = delete;
  LogRingBuffer(LogRingBuffer&&) = delete;
  LogRingBuffer& operator=(LogRingBuffer&&) = delete;

  // The only reason why Append takes three arguments and not one is just
  // because the only user (logging.cc) happens to build the log messages in
  // three separate parts. They just get concatenated in the end.
  void Append(StringView tstamp, StringView source, StringView log_msg) {
    static_assert((kLogRingBufSize & (kLogRingBufSize - 1)) == 0,
                  "kLogRingBufSize must be a power of two");

    // + 1 for the NUL terminator, which is used to tokenize messages.
    size_t len = tstamp.size() + source.size() + log_msg.size() + 1;
    len = std::min(len, kLogRingBufSize);

    // First reserve atomically the size in the ring buffer, so any concurrent
    // Append() won't overlap (unless too many concurrent Append() happen at the
    // same time and they wrap the buffer).
    uint32_t wr =
        wr_.fetch_add(static_cast<uint32_t>(len), std::memory_order_relaxed);
    wr = AppendPart(wr, tstamp.data(), tstamp.size());
    wr = AppendPart(wr, source.data(), source.size());
    wr = AppendPart(wr, log_msg.data(), log_msg.size());

    // This \0 is used to identify the boundaries of each message in Read().
    wr = AppendPart(wr, "\0", 1);
  }

  // Reads back the buffer in FIFO order, up to |len - 1| characters at most
  // (the -1 is because a NUL terminator is always appended, unless |len| == 0).
  // If the buffer wrapped and the oldest entry has been partially overwritten
  // it does NOT emit that. The output starts from the first non-overwritten
  // entry and proceeds up to the write pointer.
  // The string written in |dst| is guaranteed to be NUL-terminated, even if
  // |len| < buffer contents length.
  // Returns the number of bytes written in output, excluding the \0 terminator.
  size_t Read(char* dst, size_t len) {
    const uint32_t wr = wr_.load(std::memory_order_relaxed) % kLogRingBufSize;
    size_t dst_written = 0;
    enum State { FIND_FIRST_NUL = 0, SKIP_CONSECUTIVE_NUL, READBACK };

    // There are two cases here:
    // 1: We didn't wrap yet (we wrote less than kLogRingBufSize bytes)
    //    [evt1|evt2|000000000]
    //               ^ wr_ points to here.
    // 2: We wrapped at least once.
    //    [evt5|t2|evt3|evt4]
    //          ^ wr_ points to here.
    //
    // |wr_| either points to the start of a still-zero-initialized section or
    // points to a random point into the oldest event which has been partially
    // overwritten.
    // In both cases the readback logic does the following:
    // - Skip to the first \0, i.e. to the end of the current (the oldest)
    //   partially overwritten log message.
    // - Keep ignoring any consecutive \0 (to deal with case 1).
    // - Read the rest of the buffer from that point (wrapping as needed).
    State state = FIND_FIRST_NUL;
    for (uint32_t i = 0; i < kLogRingBufSize && dst_written < len; ++i) {
      const size_t cur_off = (wr + i) % kLogRingBufSize;
      const char cur = buf_[cur_off].load(std::memory_order_relaxed);
      switch (state) {
        case FIND_FIRST_NUL:
          state = (cur == '\0') ? SKIP_CONSECUTIVE_NUL : FIND_FIRST_NUL;
          break;
        case SKIP_CONSECUTIVE_NUL:
          if (cur == '\0')
            break;
          state = READBACK;
          PERFETTO_FALLTHROUGH;
        case READBACK:
          dst[dst_written++] = cur ? cur : '\n';  // Replace \0 with \n.
          break;
      }  // switch(state)
    }    // for(i in [0, kLogRingBufSize])

    // Ensure that the outputed string is null-terminated.
    if (len > 0)
      dst[std::min(dst_written, len - 1)] = '\0';
    return dst_written;
  }

 private:
  uint32_t AppendPart(uint32_t off, const char* src, size_t len) {
    for (size_t i = 0; i < len; i++) {
      const size_t woff = (off + i) % kLogRingBufSize;
      buf_[woff].store(src[i], std::memory_order_relaxed);
    }
    return static_cast<uint32_t>((off + len) % kLogRingBufSize);
  }

  // |wr_| is a monotonically increasing counter incremented on each byte
  // written. It grows >> kLogRingBufSize, it's supposed to be always used
  // mod(kLogRingBufSize). A static_assert in the .cc file ensures that
  // kLogRingBufSize is a power of two, so 32bit wrapping matches buf_ wrapping.
  std::atomic<uint32_t> wr_{};
  std::atomic<char> buf_[kLogRingBufSize]{};
};

}  // namespace base
}  // namespace perfetto

#endif  // SRC_BASE_LOG_RING_BUFFER_H_
