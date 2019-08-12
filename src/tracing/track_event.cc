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

#include "perfetto/tracing/track_event.h"

#include "perfetto/ext/base/thread_utils.h"
#include "perfetto/ext/base/time.h"
#include "perfetto/trace/interned_data/interned_data.pbzero.h"
#include "perfetto/trace/track_event/process_descriptor.pbzero.h"
#include "perfetto/trace/track_event/thread_descriptor.pbzero.h"
#include "perfetto/trace/track_event/track_event.pbzero.h"
#include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/data_source.h"

namespace perfetto {

namespace internal {

void TrackEventDataSource::OnSetup(const SetupArgs&) {}
void TrackEventDataSource::OnStart(const StartArgs&) {}
void TrackEventDataSource::OnStop(const StopArgs&) {}

// static
void TrackEventDataSource::WriteEventImpl(
    internal::TrackEventDataSource::TraceContext ctx,
    const char* category,
    const char* name,
    perfetto::protos::pbzero::TrackEvent_Type type) {
  PERFETTO_DCHECK(category);
  auto timestamp = TrackEvent::GetTimeNs();

  auto* incr_state = ctx.GetIncrementalState();
  if (incr_state->was_cleared) {
    incr_state->was_cleared = false;
    WriteSequenceDescriptors(&ctx, timestamp);
  }
  auto packet = ctx.NewTracePacket();
  packet->set_timestamp(timestamp);

  // We assume that |category| and |name| point to strings with static lifetime.
  // This means we can use their addresses as interning ids. Non-static strings
  // will work too, but can result in duplicate interning entries.
  bool new_name = !name || incr_state->legacy_names.find(name) ==
                               incr_state->legacy_names.end();
  bool new_category =
      incr_state->categories.find(category) == incr_state->categories.end();
  if (PERFETTO_UNLIKELY(new_name || new_category)) {
    auto id = packet->set_interned_data();
    if (name && new_name) {
      auto legacy_event_name = id->add_legacy_event_names();
      legacy_event_name->set_name(name, strlen(name));
      legacy_event_name->set_iid(reinterpret_cast<uint64_t>(name));
      incr_state->legacy_names[name] = reinterpret_cast<uint64_t>(name);
    }
    if (new_category) {
      auto category_name = id->add_event_categories();
      category_name->set_name(category, strlen(category));
      category_name->set_iid(reinterpret_cast<uint64_t>(category));
      incr_state->categories[category] = reinterpret_cast<uint64_t>(category);
    }
  }

  auto track_event = packet->set_track_event();
  track_event->set_type(type);
  // TODO(skyostil): Handle multiple categories.
  track_event->add_category_iids(reinterpret_cast<uint64_t>(category));
  if (name) {
    auto legacy_event = track_event->set_legacy_event();
    legacy_event->set_name_iid(reinterpret_cast<uint64_t>(name));
  }
}

// static
void TrackEventDataSource::WriteSequenceDescriptors(
    internal::TrackEventDataSource::TraceContext* ctx,
    uint64_t timestamp) {
  {
    auto packet = ctx->NewTracePacket();
    packet->set_timestamp(timestamp);
    packet->set_incremental_state_cleared(true);
    auto pd = packet->set_process_descriptor();
    pd->set_pid(getpid());
    // TODO(skyostil): Record command line.
  }
  {
    auto packet = ctx->NewTracePacket();
    packet->set_timestamp(timestamp);
    auto td = packet->set_thread_descriptor();
    td->set_pid(getpid());
    td->set_tid(perfetto::base::GetThreadId());
  }
}

}  // namespace internal

// static
void TrackEvent::Register() {
  DataSourceDescriptor dsd;
  dsd.set_name("track_event");
  internal::TrackEventDataSource::Register(dsd);
}

// static
uint64_t TrackEvent::GetTimeNs() {
  // TODO(skyostil): Consider using boot time where available.
  return static_cast<uint64_t>(perfetto::base::GetWallTimeNs().count());
}

}  // namespace perfetto

PERFETTO_DEFINE_DATA_SOURCE_STATIC_MEMBERS(
    perfetto::internal::TrackEventDataSource,
    perfetto::internal::TrackEventIncrementalState);
