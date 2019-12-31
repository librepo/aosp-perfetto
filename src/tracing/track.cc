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

#include "perfetto/tracing/track.h"

#include "perfetto/tracing/internal/track_event_data_source.h"
#include "protos/perfetto/trace/track_event/process_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/thread_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/track_descriptor.pbzero.h"

namespace perfetto {
namespace internal {

// static
TrackRegistry* TrackRegistry::instance_;

TrackRegistry::TrackRegistry() = default;
TrackRegistry::~TrackRegistry() = default;

// static
void TrackRegistry::InitializeInstance() {
  PERFETTO_DCHECK(!instance_);
  instance_ = new TrackRegistry();
}

void TrackRegistry::UpdateTrack(
    Track track,
    std::function<void(HeapTrackDescriptor*)> callback) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it_and_inserted =
      tracks_.insert(std::make_pair(track.uuid, new HeapTrackDescriptor()));
  auto track_desc = it_and_inserted.first->second.get();
  (*track_desc)->set_uuid(track.uuid);
  callback(track_desc);
}

void TrackRegistry::UpdateProcessTrack(
    ProcessTrack track,
    std::function<void(HeapTrackDescriptor*,
                       protos::pbzero::ProcessDescriptor*)> callback) {
  UpdateTrack(track, [&](TrackRegistry::HeapTrackDescriptor* desc) {
    auto pd = (*desc)->set_process();
    pd->set_pid(track.pid);
    callback(desc, pd);
  });
}

void TrackRegistry::UpdateThreadTrack(
    ThreadTrack track,
    std::function<void(HeapTrackDescriptor*, protos::pbzero::ThreadDescriptor*)>
        callback) {
  UpdateTrack(track, [&](TrackRegistry::HeapTrackDescriptor* desc) {
    auto td = (*desc)->set_thread();
    td->set_pid(track.pid);
    td->set_tid(track.tid);
    callback(desc, td);
  });
}

void TrackRegistry::UpdateAsyncTrack(
    AsyncTrack track,
    std::function<void(HeapTrackDescriptor*)> callback) {
  UpdateTrack(track, [&](TrackRegistry::HeapTrackDescriptor* desc) {
    (*desc)->set_type(protos::pbzero::TrackDescriptor::TYPE_ASYNC);
    if (track.pid) {
      (*desc)->set_process()->set_pid(track.pid);
    } else if (track.pid) {
      (*desc)->set_thread()->set_tid(track.tid);
    }
    callback(desc);
  });
}

void TrackRegistry::EraseTrack(Track track) {
  std::lock_guard<std::mutex> lock(mutex_);
  tracks_.erase(track.uuid);
}

void TrackRegistry::ForEachTrack(
    std::function<void(HeapTrackDescriptor*)> callback) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto& it : tracks_) {
    callback(it.second.get());
  }
}

}  // namespace internal
}  // namespace perfetto
