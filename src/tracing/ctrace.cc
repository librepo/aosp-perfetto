/*
 * Copyright (C) 2032 The Android Open Source Project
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

#include "perfetto/tracing/ctrace.h"

#include <stdio.h>

#include <atomic>
#include <fstream>

// Use a dedicated namespace to avoid colliding with other usages of the
// perfetto SDK (which, by default, uses the "perfetto" namespace) in the same
// linker unit. Note: the SDK supports a single namespace, can't do ::foo::bar.
#define PERFETTO_TRACK_EVENT_NAMESPACE ctrace

#include "perfetto/tracing/core/trace_config.h"
#include "perfetto/tracing/tracing.h"
#include "perfetto/tracing/track_event.h"

namespace ctrace {
namespace internal {
namespace {

// ::perfetto::Category initializer requires a const char* name. That maakes it
// impossible to create an array of N categories without knowing their names
// upfront. Here we override it just for the sake of having a default ctor,
// without polluting that to the base Category class.
struct EmptyCategory : public ::perfetto::Category {
  constexpr EmptyCategory() : ::perfetto::Category("") {}
};

constexpr size_t kMaxCategories = 255;
size_t g_num_categories = 0;
EmptyCategory g_categories[kMaxCategories]{};
std::atomic<uint8_t> g_category_state_storage[kMaxCategories];

// Must be called kCategoryRegistry to reuse the macros below.
::perfetto::internal::TrackEventCategoryRegistry
    kCategoryRegistry(0, &g_categories[0], &g_category_state_storage[0]);

}  // namespace
}  // namespace internal

PERFETTO_INTERNAL_DECLARE_TRACK_EVENT_DATA_SOURCE();

}  // namespace ctrace

PERFETTO_DECLARE_DATA_SOURCE_STATIC_MEMBERS(
    PERFETTO_TRACK_EVENT_NAMESPACE::TrackEvent,
    perfetto::internal::TrackEventDataSourceTraits);

PERFETTO_DEFINE_DATA_SOURCE_STATIC_MEMBERS(
    PERFETTO_TRACK_EVENT_NAMESPACE::TrackEvent,
    perfetto::internal::TrackEventDataSourceTraits);

namespace ctrace {
namespace internal {

extern "C" void ctrace_init(const ctrace_init_args* args) {
  printf("Initializing. Caller API version: %d\n", args->api_version);
  perfetto::TracingInitArgs cpp_args;
  cpp_args.backends = perfetto::kInProcessBackend;
  perfetto::Tracing::Initialize(cpp_args);
}

extern "C" void ctrace_register_categories(ctrace_category** const c_cats) {
  for (ctrace_category** c_cat_ptr = c_cats; *c_cat_ptr; ++c_cat_ptr) {
    ctrace_category* c_cat = *c_cat_ptr;
    ::perfetto::Category& cat = g_categories[g_num_categories++];
    cat.name = c_cat->name;
    // TODO this needs to be kept in sync with the instances in the registry.
    c_cat->instances = 1;  // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
    printf("+category: %s\n", c_cat->name);
  }
  kCategoryRegistry.set_category_count_internal(g_num_categories);
  ::PERFETTO_TRACK_EVENT_NAMESPACE::TrackEvent::Register();
}

extern "C" void ctrace_track_event_add(struct ctrace_category*,
                                       uint32_t /*instance_idx*/,
                                       int32_t event_type,
                                       const char* event_name) {
  // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
  // TODO here's the problem: we cannot know the kIndex at constexpr time.
  // We could know on the call-site on the C header, but still, here we have no
  // other option than passing it as an argument, which remove the constexpr.
  // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
  static constexpr size_t kIndex = 0;  // TODO derive from |cat|
  namespace tns = ::PERFETTO_TRACK_EVENT_NAMESPACE;

  // TODO this doesn't work. TraceForCategory expects the whole bitmap for the
  // all instances, but here I think we should do the loop on the caller side.
  uint32_t instances = 1;
  auto type =
      static_cast<perfetto::protos::pbzero::TrackEvent::Type>(event_type);
  tns::TrackEvent::TraceForCategory<kIndex>(instances, nullptr, event_name,
                                            type);
}

// TODO these require passing more TraceConfig params from |c_cfg|. Right now we
// harcode everything for the sake of e2e testing.
extern "C" ctrace_trace_session_handle ctrace_trace_start(
    const ctrace_trace_config* c_cfg) {
  // The trace config defines which types of data sources are enabled for
  // recording. In this example we just need the "track_event" data source,
  // which corresponds to the TRACE_EVENT trace points.
  ::perfetto::TraceConfig cfg;
  cfg.add_buffers()->set_size_kb(1024);
  cfg.set_duration_ms(c_cfg->duration_ms);
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name("track_event");

  auto tracing_session = perfetto::Tracing::NewTrace();
  tracing_session->Setup(cfg);
  tracing_session->StartBlocking();
  return static_cast<ctrace_trace_session_handle>(tracing_session.release());
}

extern "C" void ctrace_trace_stop(ctrace_trace_session_handle handle) {
  std::unique_ptr<perfetto::TracingSession> tracing_session(
      static_cast<perfetto::TracingSession*>(handle));
  ::PERFETTO_TRACK_EVENT_NAMESPACE::TrackEvent::Flush();
  tracing_session->StopBlocking();
  std::vector<char> trace_data(tracing_session->ReadTraceBlocking());

  // Write the result into a file.
  // Note: To save memory with longer traces, you can tell Perfetto to write
  // directly into a file by passing a file descriptor into Setup() above.
  std::ofstream output;
  output.open("example.pftrace", std::ios::out | std::ios::binary);
  output.write(&trace_data[0], static_cast<long>(trace_data.size()));
  output.close();
}

}  // namespace internal
}  // namespace ctrace
