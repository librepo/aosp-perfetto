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
// a ReadBack() to read the events in FIFO order.
// The ReadBack() is non-destructive and makes an effort to avoid returning a
// truncated event in case of wrapping (it starts from the first non-trucated
// event).
//
// Thread safety considerations:
// - The Append() method can be called concurrently by several threads, unless
//   there are so many concurrent threads so that SUM(logs.size) >
//   kLogRingBufSize, in which case some events will contain a mix of strings.
// - The ReadBack() method is not thread safe and shouldn't be called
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
    // Append() won't overlap (unless too many concurrent appens happen at the
    // same time and they wrap the buffer).
    uint32_t wr =
        wr_.fetch_add(static_cast<uint32_t>(len), std::memory_order_relaxed);
    wr = AppendPart(wr, tstamp.data(), tstamp.size());
    wr = AppendPart(wr, source.data(), source.size());
    wr = AppendPart(wr, log_msg.data(), log_msg.size());
    wr = AppendPart(wr, "\0", 1);
  }

  // Reads back the buffer in FIFO order, up to |len| character at most.
  // If the buffer wrapped and the olest entry has been partially overwritten
  // it does NOT emit that. The output starts from the first non-overwritten
  // entry and proceeds up to the write pointer.
  // The string written in |dst| is guaranteed to be NUL-terminated, even if
  // |len| < buffer contents length.
  // Returns the number of bytes written in output, excluding the \0 terminator.
  size_t ReadBack(char* dst, size_t len) {
    const uint32_t wr = wr_.load(std::memory_order_relaxed) % kLogRingBufSize;
    size_t dst_written = 0;
    enum State { FIND_FIRST_NUL = 0, SKIP_CONSECUTIVE_NUL, READBACK };

    State state = FIND_FIRST_NUL;
    for (uint32_t i = 0; i < kLogRingBufSize && dst_written < len; ++i) {
      const char cur =
          buf_[(wr + i) % kLogRingBufSize].load(std::memory_order_relaxed);
      switch (state) {
        case FIND_FIRST_NUL:
          state = (cur == '\0') ? SKIP_CONSECUTIVE_NUL : FIND_FIRST_NUL;
          break;
        case SKIP_CONSECUTIVE_NUL:
          if ((cur != '\0')) {
            state = READBACK;
            --i;  // Un-consume the current non-NUL char.
          }
          break;
        case READBACK:
          // Replace \0 with \n.
          dst[dst_written++] = cur ? cur : '\n';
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

  std::atomic<uint32_t> wr_{};
  std::atomic<char> buf_[kLogRingBufSize]{};
};

}  // namespace base
}  // namespace perfetto

#endif  // SRC_BASE_LOG_RING_BUFFER_H_
