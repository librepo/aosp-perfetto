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

struct TrackEventTrack {
  enum class Type {
    SYNC,
    ASYNC,
  };

  const uint64_t uuid;
  const char* const name;
  base::PlatformProcessId pid;
  base::PlatformThreadID tid;
  const Type type;

 protected:
  TrackEventTrack(Type type_,
                  uint64_t id = 0,
                  base::PlatformProcessId pid_ = 0,
                  base::PlatformThreadID tid_ = 0,
                  const char* name_ = nullptr)
      : uuid(Hash(static_cast<size_t>(type_)) ^ Hash(id) ^
             Hash(static_cast<size_t>(pid_)) ^ Hash(static_cast<size_t>(tid_)) ^
             Hash(reinterpret_cast<size_t>(name_))),
        name(name_),
        pid(pid_),
        tid(tid_),
        type(type_) {}

  static size_t Hash(size_t v) { return std::hash<size_t>()(v); }
};

struct ThreadTrack : public TrackEventTrack {
  static constexpr base::PlatformThreadID kCurrentThreadId =
      std::numeric_limits<base::PlatformThreadID>::max();

  static ThreadTrack Current() {
    return ThreadTrack(ThreadTrack::kCurrentThreadId);
  }

  static ThreadTrack ForThread(base::PlatformThreadID tid_) {
    return ThreadTrack(tid_);
  }

 private:
  ThreadTrack(base::PlatformThreadID tid_)
      : TrackEventTrack(Type::SYNC, /* id */ 0, /* pid */ 0, tid_) {}
};

struct AsyncTrack : public TrackEventTrack {
  // Defaults to thread-scoped.
  AsyncTrack(uint64_t id, const char* name_)
      : AsyncTrack(id, /*pid */ 0, /* tid */ 0, name_) {}

  static AsyncTrack Global(uint64_t id, const char* name_ = nullptr) {
    return AsyncTrack(id, /* pid */ 0, /* tid */ 0, name_);
  }

#if 0
  static AsyncTrack Process(uint64_t id,
                                      const char* name_ = nullptr) {
    return AsyncTrack(id, ProcessTrack::kCurrentProcessId, 0, name_);
  }
#endif

  static AsyncTrack Thread(uint64_t id, const char* name_ = nullptr) {
    return AsyncTrack(id, 0, ThreadTrack::kCurrentThreadId, name_);
  }

 private:
  AsyncTrack(uint64_t id,
             base::PlatformProcessId pid_,
             base::PlatformThreadID tid_,
             const char* name_)
      : TrackEventTrack(Type::ASYNC, id, pid_, tid_, name_) {}
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_TRACK_H_
