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

#include "perfetto/trace/interned_data/interned_data.pbzero.h"
#include "perfetto/trace/track_event/track_event.pbzero.h"
#include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/data_source.h"

namespace perfetto {
namespace {

uint32_t NextInterningId() {
  static std::atomic<uint32_t> counter{0};
  return ++counter;
}

}  // namespace

namespace internal {

void TrackEventDataSource::OnSetup(const SetupArgs&) {}
void TrackEventDataSource::OnStart(const StartArgs&) {}
void TrackEventDataSource::OnStop(const StopArgs&) {}

}  // namespace internal

// static
void TrackEvent::Register() {
  DataSourceDescriptor dsd;
  dsd.set_name("track_event");
  internal::TrackEventDataSource::Register(dsd);
}

// static
void TrackEvent::WriteEvent(internal::TrackEventDataSource::TraceContext ctx,
                            const char* category,
                            const char* name,
                            char phase) {
  auto packet = ctx.NewTracePacket();
  // TODO: Timing.
  packet->set_timestamp(123);

  // TODO: Real interning.
  auto interned_data = packet->set_interned_data();
  auto interned_cat = interned_data->add_event_categories();
  auto cat_iid = NextInterningId();
  interned_cat->set_iid(cat_iid);
  interned_cat->set_name(category);

  auto interned_name = interned_data->add_legacy_event_names();
  auto name_iid = NextInterningId();
  interned_name->set_iid(name_iid);
  interned_name->set_name(name);

  auto track_event = packet->set_track_event();

  // TODO: Handle multiple categories.
  track_event->add_category_iids(cat_iid);

  auto legacy_event = track_event->set_legacy_event();
  legacy_event->set_name_iid(name_iid);
  legacy_event->set_phase(phase);
}

}  // namespace perfetto

PERFETTO_DEFINE_DATA_SOURCE_STATIC_MEMBERS(
    perfetto::internal::TrackEventDataSource);
