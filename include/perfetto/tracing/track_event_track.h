/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_TRACING_TRACK_EVENT_TRACK_H_
#define INCLUDE_PERFETTO_TRACING_TRACK_EVENT_TRACK_H_

#include <stdint.h>
#include <limits>

#include "perfetto/base/proc_utils.h"
#include "perfetto/base/thread_utils.h"

namespace perfetto {

struct Track {
  const uint64_t uuid;

  explicit constexpr Track(uint64_t uuid_) : uuid(uuid_) {
    static_assert(sizeof(*this) == sizeof(uint64_t),
                  "Don't add any fields to the track base class.");
  }

  static size_t Hash(size_t v) { return std::hash<size_t>()(v); }
};

// A process track represents the main thread of the application.
struct ProcessTrack : public Track {
  base::PlatformProcessId pid;

  static ProcessTrack OnCurrentProcess() {
    return ProcessTrack(base::GetProcessId());
  }

  static ProcessTrack OnProcess(base::PlatformProcessId pid_) {
    return ProcessTrack(pid_);
  }

 private:
  static constexpr uint64_t kSalt = 1ull << 62;

  explicit ProcessTrack(base::PlatformProcessId pid_)
      : Track(kSalt ^ Hash(static_cast<size_t>(pid_))), pid(pid_) {}
};

// A thread track is associated with a specific thread of execution.
struct ThreadTrack : public Track {
  base::PlatformProcessId pid;
  base::PlatformThreadID tid;

  static ThreadTrack OnCurrentThread() {
    return ThreadTrack(base::GetThreadId());
  }

  static ThreadTrack OnThread(base::PlatformThreadID tid_) {
    return ThreadTrack(tid_);
  }

 private:
  static constexpr uint64_t kSalt = 2ull << 62;

  explicit ThreadTrack(base::PlatformThreadID tid_,
                       base::PlatformProcessId pid_ = base::GetProcessId())
      : Track(kSalt ^ Hash(static_cast<size_t>(pid_) << 32) ^
              Hash(static_cast<size_t>(tid_))),
        pid(pid_),
        tid(tid_) {}
};

struct AsyncTrack : public Track {
  base::PlatformProcessId pid;
  base::PlatformThreadID tid;

  // Defaults to thread-scoped.
  explicit AsyncTrack(uint64_t id)
      : AsyncTrack(id, /*pid */ 0, base::GetThreadId()) {}

  static AsyncTrack Global(uint64_t id) {
    return AsyncTrack(id, /* pid */ 0, /* tid */ 0);
  }

  static AsyncTrack OnCurrentThread(uint64_t id) {
    return AsyncTrack(id, /* pid */ 0, base::GetThreadId());
  }

  static AsyncTrack OnCurrentProcess(uint64_t id) {
    return AsyncTrack(id, base::GetProcessId(), /* tid */ 0);
  }

 private:
  static constexpr uint64_t kSalt = 3ull << 62;

  AsyncTrack(uint64_t id,
             base::PlatformProcessId pid_,
             base::PlatformThreadID tid_)
      : Track(kSalt ^ Hash(static_cast<size_t>(id)) ^
              Hash(static_cast<size_t>(pid_) << 32) ^
              Hash(static_cast<size_t>(tid_))),
        pid(pid_),
        tid(tid_) {}
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_TRACK_H_
