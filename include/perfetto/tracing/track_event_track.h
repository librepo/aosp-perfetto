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

namespace perfetto {

struct TrackEventTrack {
  enum class Type {
    THREAD,
    PROCESS,
    ASYNC_GLOBAL,
    ASYNC_PROCESS,
    ASYNC_THREAD,
  };

  constexpr TrackEventTrack(Type type_, uint64_t uuid_, const char* name_)
      : type(type_), uuid(uuid_), name(name_) {}

  const Type type;
  const uint64_t uuid;
  const char* const name;
};

struct ThreadTrack : public TrackEventTrack {
  static constexpr uint64_t kCurrentThreadId =
      std::numeric_limits<int64_t>::max();

  static constexpr ThreadTrack Current() {
    return ThreadTrack(ThreadTrack::kCurrentThreadId);
  }

  static constexpr ThreadTrack ForThread(uint64_t tid) {
    return ThreadTrack(tid);
  }

 private:
  constexpr ThreadTrack(uint64_t tid)
      : TrackEventTrack(Type::THREAD, tid, nullptr) {}
};

struct AsyncTrack : public TrackEventTrack {
  // Defaults to thread-scoped.
  constexpr AsyncTrack(uint64_t uuid_, const char* name_)
      : TrackEventTrack(Type::ASYNC_THREAD, uuid_, name_) {}

  static constexpr AsyncTrack Global(uint64_t uuid_,
                                     const char* name_ = nullptr) {
    return AsyncTrack(Type::ASYNC_GLOBAL, uuid_, name_);
  }

  static constexpr AsyncTrack Process(uint64_t uuid_,
                                      const char* name_ = nullptr) {
    return AsyncTrack(Type::ASYNC_PROCESS, uuid_, name_);
  }

  static constexpr AsyncTrack Thread(uint64_t uuid_,
                                     const char* name_ = nullptr) {
    return AsyncTrack(Type::ASYNC_THREAD, uuid_, name_);
  }

 private:
  constexpr AsyncTrack(Type type_, uint64_t uuid_, const char* name_)
      : TrackEventTrack(type_, uuid_, name_) {}
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_TRACK_H_
