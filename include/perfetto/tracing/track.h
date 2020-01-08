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
#include "perfetto/protozero/message_handle.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "protos/perfetto/trace/track_event/track_descriptor.pbzero.h"

#include <stdint.h>
#include <map>
#include <thread>

namespace perfetto {

// Track events are recorded on a timeline track, which maintains the relative
// time ordering of all events on that track. Each thread has its own default
// track (ThreadTrack), which is by default where all track events are written.
// Thread tracks are grouped under their hosting process (ProcessTrack).

// Events which aren't strictly scoped to a thread or a process, or don't
// correspond to synchronous code execution on a thread can use a custom
// track (ThreadTrack, ProcessTrack or AsyncTrack). A custom track can also
// optionally be parented to a thread or a process.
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
//       track, [](perfetto::protos::pbzero::TrackDescriptor* desc) {
//         desc->set_name("MyAsyncTrack");
//       });
//
// The metadata remains valid between tracing sessions. To free up data for a
// track, call EraseTracDescriptor:
//
//   perfetto::TrackEvent::EraseTrackDescriptor(track);
//
struct Track {
  const uint64_t uuid;

  constexpr Track() : uuid(0) {}
  explicit constexpr Track(uint64_t uuid_) : uuid(uuid_) {
    static_assert(sizeof(*this) == sizeof(uint64_t),
                  "Don't add any fields to the track base class.");
  }

  operator bool() const { return uuid; }
  void Serialize(protos::pbzero::TrackDescriptor*) const;

 protected:
  static constexpr uint64_t kProcessTag = 1ull << 62;
  static constexpr uint64_t kThreadTag = 2ull << 62;
  static constexpr uint64_t kAsyncTag = 3ull << 62;
};

// A process track represents events that describe the state of the entire
// application (e.g., counter events).
struct ProcessTrack : public Track {
  const base::PlatformProcessId pid;

  static ProcessTrack ForCurrentProcess() {
    return ProcessTrack(base::GetProcessId());
  }

  static constexpr ProcessTrack ForProcess(base::PlatformProcessId pid_) {
    return ProcessTrack(pid_);
  }

  void Serialize(protos::pbzero::TrackDescriptor*) const;

 private:
  explicit constexpr ProcessTrack(base::PlatformProcessId pid_)
      : Track(kProcessTag | static_cast<uint64_t>(pid_) << 32), pid(pid_) {}
};

// A thread track is associated with a specific thread of execution.
struct ThreadTrack : public Track {
  const base::PlatformProcessId pid;
  const base::PlatformThreadID tid;

  static ThreadTrack ForCurrentThread() {
    return ThreadTrack(base::GetThreadId());
  }

  static constexpr ThreadTrack ForThread(
      base::PlatformThreadID tid_,
      base::PlatformProcessId pid_ = base::GetProcessId()) {
    return ThreadTrack(tid_, pid_);
  }

  void Serialize(protos::pbzero::TrackDescriptor*) const;

 private:
  explicit constexpr ThreadTrack(
      base::PlatformThreadID tid_,
      base::PlatformProcessId pid_ = base::GetProcessId())
      : Track(kThreadTag | (static_cast<uint64_t>(pid_) << 32) |
              (static_cast<uint64_t>(tid_) & 0xfffffffful)),
        pid(pid_),
        tid(tid_) {}
};

// An async track can be used to group event sequences that originate from
// multiple threads or processes.
struct AsyncTrack : public Track {
  const base::PlatformProcessId pid;
  const base::PlatformThreadID tid;

  // Defaults to thread-associated.
  explicit constexpr AsyncTrack(uint64_t id)
      : AsyncTrack(id, base::GetProcessId(), base::GetThreadId()) {}

  // Creates an async track not associated with any thread or process.
  static constexpr AsyncTrack Global(uint64_t id) {
    return AsyncTrack(id, /* pid */ 0, /* tid */ 0);
  }

  static AsyncTrack ForCurrentThread(uint64_t id) {
    return AsyncTrack(id, base::GetProcessId(), base::GetThreadId());
  }

  static AsyncTrack ForCurrentProcess(uint64_t id) {
    return AsyncTrack(id, base::GetProcessId(), /* tid */ 0);
  }

  void Serialize(protos::pbzero::TrackDescriptor*) const;

 private:
  constexpr AsyncTrack(uint64_t id,
                       base::PlatformProcessId pid_,
                       base::PlatformThreadID tid_)
      : Track((kAsyncTag | id) ^ (static_cast<uint64_t>(pid_) << 32) ^
              (static_cast<uint64_t>(tid_) & 0xfffffffful)),
        pid(pid_),
        tid(tid_) {}
};

namespace internal {

// Keeps a map of uuids to serialized track descriptors and provides a
// thread-safe way to read and write them.
class TrackRegistry {
 public:
  using TrackDescriptor =
      protozero::HeapBuffered<protos::pbzero::TrackDescriptor>;

  TrackRegistry();
  ~TrackRegistry();

  static void InitializeInstance();
  static TrackRegistry* Get() { return instance_; }

  void EraseTrack(Track);

  template <typename TrackType>
  void UpdateTrack(TrackType track,
                   std::function<void(TrackDescriptor*)> callback = nullptr) {
    UpdateTrackImpl(track, [&](TrackDescriptor* desc) {
      track.Serialize((*desc).get());
      if (callback)
        callback(desc);
    });
  }

  // If |track| exists in the registry, write out the serialized track
  // descriptor for it into |packet|. Otherwise just the ephemeral track object
  // is serialized without any additional metadata.
  template <typename TrackType>
  void SerializeTrack(
      TrackType track,
      protozero::MessageHandle<protos::pbzero::TracePacket> packet) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = tracks_.find(track.uuid);
    if (it == tracks_.end()) {
      track.Serialize(packet->set_track_descriptor());
      return;
    }
    SerializeTrackDescriptor(it->second.get(), std::move(packet));
  }

  static void SerializeTrackDescriptor(
      TrackDescriptor* desc,
      protozero::MessageHandle<protos::pbzero::TracePacket> packet);

 private:
  void UpdateTrackImpl(Track, std::function<void(TrackDescriptor*)> callback);

  std::mutex mutex_;
  std::map<uint64_t /* uuid */, std::unique_ptr<TrackDescriptor>> tracks_;

  static TrackRegistry* instance_;
};

}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_H_
