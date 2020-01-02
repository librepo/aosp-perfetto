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

#ifndef INCLUDE_PERFETTO_TRACING_TRACK_H_
#define INCLUDE_PERFETTO_TRACING_TRACK_H_

#include "perfetto/base/proc_utils.h"
#include "perfetto/base/thread_utils.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace/track_event/track_descriptor.gen.h"

#include <stdint.h>
#include <map>
#include <thread>

namespace perfetto {

// Track events are recorded on a timeline track, which can be attached to a
// process (ProcessTrack) or a thread (ThreadTrack). Custom timelines can be
// created using asynchronous tracks (see AsyncTrack), which can also optionally
// be scoped to a thread or a process.
//
// A track is represented by a uuid, which must be unique across the entire
// recorded trace.
//
// For example, to record an asynchronous event, use a matching id to tie the
// begin and end events together:
//
//   TRACE_EVENT_BEGIN("category", "AsyncEvent", perfetto::AsyncTrack(8086));
//   ...
//   TRACE_EVENT_END("category", perfetto::AsyncTrack(8086));
//
// Tracks can also be annotated with metadata:
//
//   perfetto::TrackEvent::SetAsyncTrackDescriptor(
//       track, [](perfetto::protos::gen::TrackDescriptor* desc) {
//         desc->set_name("MyAsyncTrack");
//       });
//
struct Track {
  const uint64_t uuid;

  constexpr Track() : uuid(0) {}
  explicit constexpr Track(uint64_t uuid_) : uuid(uuid_) {
    static_assert(sizeof(*this) == sizeof(uint64_t),
                  "Don't add any fields to the track base class.");
  }

  static size_t Hash(size_t v) { return std::hash<size_t>()(v); }

 protected:
  static constexpr uint64_t kProcessTag = 1ull << 62;
  static constexpr uint64_t kThreadTag = 2ull << 62;
  static constexpr uint64_t kAsyncTag = 3ull << 62;
};

// A process track represents the main thread of the application.
struct ProcessTrack : public Track {
  const base::PlatformProcessId pid;

  static ProcessTrack OnCurrentProcess() {
    return ProcessTrack(base::GetProcessId());
  }

  static ProcessTrack OnProcess(base::PlatformProcessId pid_) {
    return ProcessTrack(pid_);
  }

 private:
  explicit ProcessTrack(base::PlatformProcessId pid_)
      : Track(kProcessTag ^ Hash(static_cast<size_t>(pid_))), pid(pid_) {}
};

// A thread track is associated with a specific thread of execution.
struct ThreadTrack : public Track {
  const base::PlatformProcessId pid;
  const base::PlatformThreadID tid;

  static ThreadTrack OnCurrentThread() {
    return ThreadTrack(base::GetThreadId());
  }

  static ThreadTrack OnThread(base::PlatformThreadID tid_) {
    return ThreadTrack(tid_);
  }

 private:
  explicit ThreadTrack(base::PlatformThreadID tid_,
                       base::PlatformProcessId pid_ = base::GetProcessId())
      : Track(kThreadTag ^ Hash(static_cast<size_t>(pid_) << 32) ^
              Hash(static_cast<size_t>(tid_))),
        pid(pid_),
        tid(tid_) {}
};

// An async track can be used to group event sequences that originate from
// multiple threads or processes.
struct AsyncTrack : public Track {
  const base::PlatformProcessId pid;
  const base::PlatformThreadID tid;

  // Defaults to thread-scoped.
  explicit AsyncTrack(uint64_t id)
      : AsyncTrack(id, /*pid */ 0, base::GetThreadId()) {}

  // Creates an async track not associated with any thread or process.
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
  AsyncTrack(uint64_t id,
             base::PlatformProcessId pid_,
             base::PlatformThreadID tid_)
      : Track(kAsyncTag ^ Hash(static_cast<size_t>(id)) ^
              Hash(static_cast<size_t>(pid_) << 32) ^
              Hash(static_cast<size_t>(tid_))),
        pid(pid_),
        tid(tid_) {}
};

namespace internal {

class TrackRegistry {
 public:
  TrackRegistry();
  ~TrackRegistry();

  static void InitializeInstance();
  static TrackRegistry* Get() { return instance_; }

  void UpdateTrack(Track,
                   std::function<void(protos::gen::TrackDescriptor*)> callback);

  void UpdateProcessTrack(
      ProcessTrack,
      std::function<void(protos::gen::TrackDescriptor*)> callback);

  void UpdateThreadTrack(
      ThreadTrack,
      std::function<void(protos::gen::TrackDescriptor*)> callback);

  void UpdateAsyncTrack(
      AsyncTrack,
      std::function<void(protos::gen::TrackDescriptor*)> callback);

  void EraseTrack(Track);
  void ForEachTrack(
      std::function<void(const protos::gen::TrackDescriptor&)> callback);

 private:
  std::mutex mutex_;
  std::map<uint64_t /* uuid */, protos::gen::TrackDescriptor> tracks_;

  static TrackRegistry* instance_;
};

}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_H_
