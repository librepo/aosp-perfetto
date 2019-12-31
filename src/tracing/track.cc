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
#include "protos/perfetto/trace/track_event/process_descriptor.gen.h"
#include "protos/perfetto/trace/track_event/thread_descriptor.gen.h"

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
    std::function<void(protos::gen::TrackDescriptor*)> callback) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto& track_desc = tracks_[track.uuid];
  track_desc.set_uuid(track.uuid);
  callback(&track_desc);
}

void TrackRegistry::UpdateProcessTrack(
    ProcessTrack track,
    std::function<void(protos::gen::TrackDescriptor*)> callback) {
  UpdateTrack(track, [&](protos::gen::TrackDescriptor* desc) {
    auto pd = desc->mutable_process();
    pd->set_pid(track.pid);
    callback(desc);
  });
}

void TrackRegistry::UpdateThreadTrack(
    ThreadTrack track,
    std::function<void(protos::gen::TrackDescriptor*)> callback) {
  UpdateTrack(track, [&](protos::gen::TrackDescriptor* desc) {
    auto td = desc->mutable_thread();
    td->set_pid(track.pid);
    td->set_tid(track.tid);
    callback(desc);
  });
}

void TrackRegistry::UpdateAsyncTrack(
    AsyncTrack track,
    std::function<void(protos::gen::TrackDescriptor*)> callback) {
  UpdateTrack(track, [&](protos::gen::TrackDescriptor* desc) {
    desc->set_type(protos::gen::TrackDescriptor::TYPE_ASYNC);
    if (track.pid) {
      desc->mutable_process()->set_pid(track.pid);
    } else if (track.pid) {
      desc->mutable_thread()->set_tid(track.tid);
    }
    callback(desc);
  });
}

void TrackRegistry::EraseTrack(Track track) {
  std::lock_guard<std::mutex> lock(mutex_);
  tracks_.erase(track.uuid);
}

void TrackRegistry::ForEachTrack(
    std::function<void(const protos::gen::TrackDescriptor&)> callback) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto& it : tracks_) {
    callback(it.second);
  }
}

}  // namespace internal
}  // namespace perfetto
