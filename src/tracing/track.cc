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

namespace perfetto {

void Track::Serialize(protos::pbzero::TrackDescriptor* desc) const {
  desc->set_uuid(uuid);
}

void ProcessTrack::Serialize(protos::pbzero::TrackDescriptor* desc) const {
  Track::Serialize(desc);
  auto pd = desc->set_process();
  pd->set_pid(pid);
  // TODO(skyostil): Record command line.
}

void ThreadTrack::Serialize(protos::pbzero::TrackDescriptor* desc) const {
  Track::Serialize(desc);
  auto td = desc->set_thread();
  td->set_pid(pid);
  td->set_tid(tid);
  // TODO(skyostil): Record thread name.
}

void AsyncTrack::Serialize(protos::pbzero::TrackDescriptor* desc) const {
  Track::Serialize(desc);
  if (tid) {
    desc->set_parent_uuid(ThreadTrack::ForThread(tid, pid).uuid);
  } else if (pid) {
    desc->set_parent_uuid(ProcessTrack::ForProcess(pid).uuid);
  }
}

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

void TrackRegistry::UpdateTrackImpl(
    Track track,
    std::function<void(TrackDescriptor*)> callback) {
  std::lock_guard<std::mutex> lock(mutex_);
  constexpr size_t kInitialSliceSize = 32;
  constexpr size_t kMaximumSliceSize = 4096;
  TrackDescriptor* track_desc;
  tracks_[track.uuid].reset(
      (track_desc = new TrackDescriptor(kInitialSliceSize, kMaximumSliceSize)));
  callback(track_desc);
}

void TrackRegistry::EraseTrack(Track track) {
  std::lock_guard<std::mutex> lock(mutex_);
  tracks_.erase(track.uuid);
}

void TrackRegistry::ForEachTrack(
    std::function<void(uint64_t, TrackDescriptor*)> callback) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto& it : tracks_)
    callback(it.first, it.second.get());
}

// static
void TrackRegistry::SerializeTrackDescriptor(
    TrackDescriptor* desc,
    protozero::MessageHandle<protos::pbzero::TracePacket> packet) {
  auto ranges = desc->GetRanges();
  packet->AppendScatteredBytes(
      perfetto::protos::pbzero::TracePacket::kTrackDescriptorFieldNumber,
      &ranges[0], ranges.size());
}

}  // namespace internal
}  // namespace perfetto
