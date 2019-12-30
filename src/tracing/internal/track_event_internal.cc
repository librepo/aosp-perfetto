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

#include "perfetto/tracing/internal/track_event_internal.h"

#include "perfetto/base/proc_utils.h"
#include "perfetto/base/thread_utils.h"
#include "perfetto/base/time.h"
#include "perfetto/tracing/core/data_source_config.h"
#include "perfetto/tracing/track_event.h"
#include "perfetto/tracing/track_event_category_registry.h"
#include "perfetto/tracing/track_event_interned_data_index.h"
#include "protos/perfetto/common/data_source_descriptor.gen.h"
#include "protos/perfetto/trace/clock_snapshot.pbzero.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/trace_packet_defaults.pbzero.h"
#include "protos/perfetto/trace/track_event/debug_annotation.pbzero.h"
#include "protos/perfetto/trace/track_event/process_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/thread_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/track_descriptor.pbzero.h"

namespace perfetto {
namespace internal {

BaseTrackEventInternedDataIndex::~BaseTrackEventInternedDataIndex() = default;

TrackRegistry::TrackRegistry() = default;
TrackRegistry::~TrackRegistry() = default;

// static
void TrackRegistry::InitializeInstance() {
  PERFETTO_DCHECK(!instance_);
  instance_ = new TrackRegistry();
}

void TrackRegistry::UpdateTrack(
    Track track,
    std::function<void(protos::pbzero::TrackDescriptor*)> callback) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it_and_inserted =
      tracks_.insert(std::make_pair(track.uuid, new HeapTrackDescriptor()));
  auto track_desc = it_and_inserted.first->second.get();
  (*track_desc)->set_uuid(track.uuid);
  callback(track_desc->get());
  updated_uuids_.fetch_or(track.uuid, std::memory_order_relaxed);
}

void TrackRegistry::UpdateTrack(
    ProcessTrack track,
    std::function<void(protos::pbzero::ProcessDescriptor*)> callback) {
  UpdateTrack(track, [&](protos::pbzero::TrackDescriptor* desc) {
    auto pd = desc->set_process();
    pd->set_pid(track.pid);
    callback(pd);
  });
}

void TrackRegistry::UpdateTrack(
    ThreadTrack track,
    std::function<void(protos::pbzero::ThreadDescriptor*)> callback) {
  UpdateTrack(track, [&](protos::pbzero::TrackDescriptor* desc) {
    auto td = desc->set_thread();
    td->set_pid(track.pid);
    td->set_tid(track.tid);
    callback(td);
  });
}

void TrackRegistry::UpdateTrack(
    AsyncTrack track,
    std::function<void(protos::pbzero::TrackDescriptor*)> callback) {
  UpdateTrack(static_cast<Track>(track),
              [&](protos::pbzero::TrackDescriptor* desc) {
                desc->set_type(protos::pbzero::TrackDescriptor::TYPE_ASYNC);
                if (track.pid) {
                  desc->set_process()->set_pid(track.pid);
                } else if (track.pid) {
                  desc->set_thread()->set_tid(track.tid);
                }
                callback(desc);
              });
}

// static
TrackRegistry* TrackRegistry::instance_;

namespace {

std::atomic<perfetto::base::PlatformThreadID> g_main_thread;

// Tracks overview:
//
// Trace events can be associated with different types of tracks:
//
// - Thread
// - Async for thread
// - Async for process
// - Globally async
//
// Each track is idenfified by a UUID and can have the following attributes:
//
// - name
// - parent
// - type
// - pid (incl. process descriptor)
// - tid (incl. thread descriptor)
// - possible future properties
//
// In other words, we have a uuid => track descriptor relationship, which needs
// to persist even when tracing is disabled.
//
// At runtime, we need to check if the track descriptors for any of the tracks
// have changed and emit them to the trace.
//
// How to store the track descriptors? As long as we use uuids consistently, it
// doesn't matter which thread emits the descriptor. One option is to maintain
// the map as a copy-on-write structure that is flushed into the trace at the
// next trace event. However the map needs to remain valid between tracing
// sessions, so it should stay allocated.
//
// The track descriptors can also be mutated by several threads concurrently,
// and we don't want to pay the cost of a lock when flushing them to the trace.

struct InternedEventCategory
    : public TrackEventInternedDataIndex<
          InternedEventCategory,
          perfetto::protos::pbzero::InternedData::kEventCategoriesFieldNumber,
          const char*,
          SmallInternedDataTraits> {
  static void Add(protos::pbzero::InternedData* interned_data,
                  size_t iid,
                  const char* value) {
    auto category = interned_data->add_event_categories();
    category->set_iid(iid);
    category->set_name(value);
  }
};

struct InternedEventName
    : public TrackEventInternedDataIndex<
          InternedEventName,
          perfetto::protos::pbzero::InternedData::kEventNamesFieldNumber,
          const char*,
          SmallInternedDataTraits> {
  static void Add(protos::pbzero::InternedData* interned_data,
                  size_t iid,
                  const char* value) {
    auto name = interned_data->add_event_names();
    name->set_iid(iid);
    name->set_name(value);
  }
};

struct InternedDebugAnnotationName
    : public TrackEventInternedDataIndex<
          InternedDebugAnnotationName,
          perfetto::protos::pbzero::InternedData::
              kDebugAnnotationNamesFieldNumber,
          const char*,
          SmallInternedDataTraits> {
  static void Add(protos::pbzero::InternedData* interned_data,
                  size_t iid,
                  const char* value) {
    auto name = interned_data->add_debug_annotation_names();
    name->set_iid(iid);
    name->set_name(value);
  }
};

constexpr protos::pbzero::ClockSnapshot::Clock::BuiltinClocks GetClockType() {
#if !PERFETTO_BUILDFLAG(PERFETTO_OS_MACOSX) && \
    !PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
  return protos::pbzero::ClockSnapshot::Clock::BOOTTIME;
#else
  return protos::pbzero::ClockSnapshot::Clock::MONOTONIC;
#endif
}

uint64_t GetTimeNs() {
  if (GetClockType() == protos::pbzero::ClockSnapshot::Clock::BOOTTIME)
    return static_cast<uint64_t>(perfetto::base::GetBootTimeNs().count());
  PERFETTO_DCHECK(GetClockType() ==
                  protos::pbzero::ClockSnapshot::Clock::MONOTONIC);
  return static_cast<uint64_t>(perfetto::base::GetWallTimeNs().count());
}

protozero::MessageHandle<protos::pbzero::TracePacket> NewTracePacket(
    TraceWriterBase* trace_writer,
    uint64_t timestamp,
    uint32_t seq_flags =
        protos::pbzero::TracePacket::SEQ_NEEDS_INCREMENTAL_STATE) {
  auto packet = trace_writer->NewTracePacket();
  packet->set_timestamp(timestamp);
  // TODO(skyostil): Stop emitting this for every event once the trace processor
  // understands trace packet defaults.
  if (GetClockType() != protos::pbzero::ClockSnapshot::Clock::BOOTTIME)
    packet->set_timestamp_clock_id(GetClockType());
  if (seq_flags)
    packet->set_sequence_flags(seq_flags);
  return packet;
}

void WriteTrackDescriptors(TraceWriterBase* trace_writer,
                           uint64_t timestamp,
                           bool incr_state_cleared) {
  if (incr_state_cleared) {
    NewTracePacket(trace_writer, timestamp,
                   protos::pbzero::TracePacket::SEQ_INCREMENTAL_STATE_CLEARED);

    if (perfetto::base::GetThreadId() == g_main_thread) {
      TrackRegistry::Get()->UpdateTrack(
          ProcessTrack::OnCurrentProcess(),
          [&](protos::pbzero::ProcessDescriptor*) {
            // TODO(skyostil): Record command line.
          });
    } else {
      TrackRegistry::Get()->UpdateTrack(ThreadTrack::OnCurrentThread(),
                                        [&](protos::pbzero::ThreadDescriptor*) {
                                          // TODO(skyostil): Record thread name.
                                        });
    }
  }

  auto commit_mode = incr_state_cleared ? TrackRegistry::CommitMode::ALL
                                        : TrackRegistry::CommitMode::CHANGED;
  TrackRegistry::Get()->CommitTracks(
      commit_mode,
      [&](protozero::HeapBuffered<protos::pbzero::TrackDescriptor>* desc) {
        auto packet = NewTracePacket(trace_writer, timestamp);
        auto ranges = desc->GetRanges();
        packet->AppendScatteredBytes(
            perfetto::protos::pbzero::TracePacket::kTrackDescriptorFieldNumber,
            &ranges[0], ranges.size());
      });

  if (incr_state_cleared) {
    auto packet = NewTracePacket(trace_writer, timestamp);
    auto defaults = packet->set_trace_packet_defaults();
    defaults->set_timestamp_clock_id(GetClockType());
    auto track_defaults = defaults->set_track_event_defaults();
    if (perfetto::base::GetThreadId() == g_main_thread) {
      track_defaults->set_track_uuid(ProcessTrack::OnCurrentProcess().uuid);
    } else {
      track_defaults->set_track_uuid(ThreadTrack::OnCurrentThread().uuid);
    }
  }

#if 0
  if (perfetto::base::GetThreadId() == g_main_thread) {
    auto packet = NewTracePacket(trace_writer, timestamp);
    packet->set_incremental_state_cleared(true);
    auto defaults = packet->set_trace_packet_defaults();
    defaults->set_timestamp_clock_id(GetClockType());
    auto pd = packet->set_process_descriptor();
    pd->set_pid(static_cast<int32_t>(base::GetProcessId()));
    // TODO(skyostil): Record command line.
  }
  {
    auto packet = NewTracePacket(trace_writer, timestamp);
    packet->set_incremental_state_cleared(true);
    auto defaults = packet->set_trace_packet_defaults();
    defaults->set_timestamp_clock_id(GetClockType());
    auto td = packet->set_thread_descriptor();
    td->set_pid(static_cast<int32_t>(base::GetProcessId()));
    td->set_tid(static_cast<int32_t>(perfetto::base::GetThreadId()));
  }
#endif
}

}  // namespace

// static
bool TrackEventInternal::Initialize(
    bool (*register_data_source)(const DataSourceDescriptor&)) {
  if (!g_main_thread)
    g_main_thread = perfetto::base::GetThreadId();

  perfetto::DataSourceDescriptor dsd;
  // TODO(skyostil): Advertise the known categories.
  dsd.set_name("track_event");
  return register_data_source(dsd);
}

// static
void TrackEventInternal::EnableTracing(
    const TrackEventCategoryRegistry& registry,
    const DataSourceConfig& config,
    uint32_t instance_index) {
  for (size_t i = 0; i < registry.category_count(); i++) {
    // TODO(skyostil): Support the full category config syntax instead of
    // just strict matching.
    // TODO(skyostil): Support comma-separated categories.
    if (config.legacy_config().empty() ||
        config.legacy_config() == registry.GetCategory(i)->name) {
      registry.EnableCategoryForInstance(i, instance_index);
    }
  }
}

// static
void TrackEventInternal::DisableTracing(
    const TrackEventCategoryRegistry& registry,
    uint32_t instance_index) {
  for (size_t i = 0; i < registry.category_count(); i++)
    registry.DisableCategoryForInstance(i, instance_index);
}

// static
void TrackEventInternal::SetProcessDescriptor(
    std::function<void(::perfetto::protos::pbzero::ProcessDescriptor*)>) {
  // TODO
}

// static
void TrackEventInternal::SetThreadDescriptor(
    std::function<void(::perfetto::protos::pbzero::ThreadDescriptor*)>) {
  // TODO
}

// static
EventContext TrackEventInternal::WriteEvent(
    TraceWriterBase* trace_writer,
    TrackEventIncrementalState* incr_state,
    const char* category,
    const char* name,
    perfetto::protos::pbzero::TrackEvent::Type type) {
  PERFETTO_DCHECK(category);
  PERFETTO_DCHECK(g_main_thread);
  auto timestamp = GetTimeNs();

  WriteTrackDescriptors(trace_writer, timestamp, incr_state->was_cleared);
  incr_state->was_cleared = false;
  auto packet = NewTracePacket(trace_writer, timestamp);

  // We assume that |category| and |name| point to strings with static lifetime.
  // This means we can use their addresses as interning keys.
  EventContext ctx(std::move(packet), incr_state);
  size_t category_iid = InternedEventCategory::Get(&ctx, category);

  auto track_event = ctx.event();
  track_event->set_type(type);
  // TODO(skyostil): Handle multiple categories.
  track_event->add_category_iids(category_iid);
  if (name) {
    size_t name_iid = InternedEventName::Get(&ctx, name);
    track_event->set_name_iid(name_iid);
  }
  return ctx;
}

// static
protos::pbzero::DebugAnnotation* TrackEventInternal::AddDebugAnnotation(
    perfetto::EventContext* event_ctx,
    const char* name) {
  auto annotation = event_ctx->event()->add_debug_annotations();
  annotation->set_name_iid(InternedDebugAnnotationName::Get(event_ctx, name));
  return annotation;
}

}  // namespace internal
}  // namespace perfetto
