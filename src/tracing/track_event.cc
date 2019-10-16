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

#include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/data_source.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/track_event/process_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/thread_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/track_event.pbzero.h"

#if 0
namespace perfetto {

// static
void TrackEvent::Register(
    const internal::TrackEventCategoryRegistry* category_registry) {
  PERFETTO_DCHECK(category_registry);
  // The first thread that gets initialized gets designated the main thread.
  if (!g_main_thread)
    g_main_thread = perfetto::base::GetThreadId();
  if (!g_category_registries.Contains(category_registry))
    g_category_registries.Add(category_registry);

  DataSourceDescriptor dsd;
  dsd.set_name("track_event");
  internal::TrackEventDataSource::Register(dsd);
}

}  // namespace perfetto
#endif

// FIXME
// PERFETTO_DEFINE_DATA_SOURCE_STATIC_MEMBERS(
// perfetto::internal::TrackEventDataSource,
// perfetto::internal::TrackEventIncrementalState);
