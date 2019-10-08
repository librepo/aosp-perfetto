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

#include "perfetto/ext/base/proc_utils.h"
#include "perfetto/ext/base/thread_utils.h"
#include "perfetto/tracing/core/data_source_config.h"
#include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/data_source.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/track_event/process_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/thread_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/track_event.pbzero.h"

namespace perfetto {
namespace {

// A thread safe append-only list with a fixed maximum size.
template <typename T, size_t kMaxSize = 4>
struct AppendOnlyList {
 public:
  constexpr AppendOnlyList() = default;

  void Add(T value) {
    static_assert(kMaxSize < 8 * sizeof(size_t), "AppendOnlyList is too long");
    PERFETTO_DCHECK(value);
    PERFETTO_DCHECK(!Contains(value));
    size_t i = size_.fetch_add(1, std::memory_order_relaxed);
    PERFETTO_CHECK(i < kMaxSize);
    values_[i] = value;
    valid_mask_.fetch_or(1u << i, std::memory_order_release);
    PERFETTO_DCHECK(Contains(value));
  }

  bool Contains(T value) const {
    size_t size = size_.load(std::memory_order_relaxed);
    size_t valid_mask = valid_mask_.load(std::memory_order_acquire);
    for (size_t i = 0; i < size; i++) {
      if (!(valid_mask & (1u << i)))
        continue;
      if (values_[i] == value)
        return true;
    }
    return false;
  }

  void ForEach(std::function<void(T value)> callback) {
    size_t size = size_.load();
    size_t valid_mask = valid_mask_.load(std::memory_order_acquire);
    for (size_t i = 0; i < size; i++) {
      if (!(valid_mask & (1u << i)))
        continue;
      callback(values_[i]);
    }
  }

 private:
  // Number of claimed array slots.
  std::atomic<size_t> size_ = {};
  // Bitmask of array slots that contain valid data.
  std::atomic<size_t> valid_mask_ = {};
  std::array<T, kMaxSize> values_ = {};
};

AppendOnlyList<const internal::TrackEventCategoryRegistry*>
    g_category_registries = {};
std::atomic<perfetto::base::PlatformThreadID> g_main_thread;

uint64_t GetNameIidOrZero(std::unordered_map<const char*, uint64_t>& name_map,
                          const char* name) {
  auto it = name_map.find(name);
  if (it == name_map.end())
    return 0;
  return it->second;
}

}  // namespace

namespace internal {

// static
int TrackEventDataSource::s_instances = {};

void TrackEventDataSource::OnSetup(const SetupArgs& args) {
  g_category_registries.ForEach(
      [&args](const TrackEventCategoryRegistry* registry) {
        for (size_t i = 0; i < registry->category_count(); i++) {
          // TODO(skyostil): Support the full category config syntax instead of
          // just strict matching.
          // TODO(skyostil): Support comma-separated categories.
          if (args.config->legacy_config().empty() ||
              args.config->legacy_config() == registry->GetCategory(i)->name) {
            registry->EnableCategory(args.instance_index, i);
          }
        }
      });
}

void TrackEventDataSource::OnStart(const StartArgs& args) {
  // Update the approximate category state only when tracing starts instead of
  // in OnSetup, since another session might reset it in the meanwhile.
  g_category_registries.ForEach(
      [&args](const TrackEventCategoryRegistry* registry) {
        registry->UpdateApproximateState(args.instance_index);
      });
  s_instances++;
}

void TrackEventDataSource::OnStop(const StopArgs& args) {
  g_category_registries.ForEach(
      [&args](const TrackEventCategoryRegistry* registry) {
        for (size_t i = 0; i < registry->category_count(); i++)
          registry->DisableCategory(args.instance_index, i);
      });

  --s_instances;
  PERFETTO_DCHECK(s_instances >= 0);

  // If this was the last active track event tracing session, we can reset the
  // global approximate state for all categories across all sessions.
  if (!s_instances)
    TrackEventCategoryRegistry::ResetApproximateState();
}

// static
void TrackEventDataSource::WriteEvent(
    internal::TrackEventDataSource::TraceContext ctx,
    const char* category,
    const char* name,
    perfetto::protos::pbzero::TrackEvent::Type type) {
  PERFETTO_DCHECK(category);
  PERFETTO_DCHECK(g_main_thread);
  auto timestamp = TrackEvent::GetTimeNs();

  auto* incr_state = ctx.GetIncrementalState();
  if (incr_state->was_cleared) {
    incr_state->was_cleared = false;
    WriteSequenceDescriptors(&ctx, timestamp);
  }
  auto packet = ctx.NewTracePacket();
  packet->set_timestamp(timestamp);

  // We assume that |category| and |name| point to strings with static lifetime.
  // This means we can use their addresses as interning keys.
  uint64_t name_iid = GetNameIidOrZero(incr_state->event_names, name);
  uint64_t category_iid = GetNameIidOrZero(incr_state->categories, category);
  if (PERFETTO_UNLIKELY((name && !name_iid) || !category_iid)) {
    auto id = packet->set_interned_data();
    if (name && !name_iid) {
      auto event_name = id->add_event_names();
      name_iid = incr_state->event_names.size() + 1;
      event_name->set_name(name, strlen(name));
      event_name->set_iid(name_iid);
      incr_state->event_names[name] = name_iid;
    }
    if (!category_iid) {
      auto category_name = id->add_event_categories();
      category_iid = incr_state->categories.size() + 1;
      category_name->set_name(category, strlen(category));
      category_name->set_iid(category_iid);
      incr_state->categories[category] = category_iid;
    }
  }

  auto track_event = packet->set_track_event();
  track_event->set_type(type);
  // TODO(skyostil): Handle multiple categories.
  track_event->add_category_iids(category_iid);
  if (name) {
    auto legacy_event = track_event->set_legacy_event();
    legacy_event->set_name_iid(name_iid);
  }
}

// static
void TrackEventDataSource::WriteSequenceDescriptors(
    internal::TrackEventDataSource::TraceContext* ctx,
    uint64_t timestamp) {
  if (perfetto::base::GetThreadId() == g_main_thread) {
    auto packet = ctx->NewTracePacket();
    packet->set_timestamp(timestamp);
    packet->set_incremental_state_cleared(true);
    auto pd = packet->set_process_descriptor();
    pd->set_pid(static_cast<int32_t>(base::GetProcessId()));
    // TODO(skyostil): Record command line.
  }
  {
    auto packet = ctx->NewTracePacket();
    packet->set_timestamp(timestamp);
    auto td = packet->set_thread_descriptor();
    td->set_pid(static_cast<int32_t>(base::GetProcessId()));
    td->set_tid(static_cast<int32_t>(perfetto::base::GetThreadId()));
  }
}

}  // namespace internal

// static
void TrackEvent::Register(
    const internal::TrackEventCategoryRegistry* category_registry) {
  PERFETTO_DCHECK(category_registry);
  PERFETTO_DCHECK(!g_main_thread ||
                  g_main_thread == perfetto::base::GetThreadId());
  g_main_thread = perfetto::base::GetThreadId();
  if (!g_category_registries.Contains(category_registry))
    g_category_registries.Add(category_registry);

  DataSourceDescriptor dsd;
  dsd.set_name("track_event");
  internal::TrackEventDataSource::Register(dsd);
}

}  // namespace perfetto

PERFETTO_DEFINE_DATA_SOURCE_STATIC_MEMBERS(
    perfetto::internal::TrackEventDataSource,
    perfetto::internal::TrackEventIncrementalState);
