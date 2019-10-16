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

#include "src/tracing/test/tracing_module.h"

#include <stdio.h>

// This file is for checking that multiple sets of trace event categories can be
// combined into the same program.
#define PERFETTO_CATEGORY_NAMESPACE perfetto_tracing_module

#include "perfetto/tracing/track_event.h"

PERFETTO_DEFINE_CATEGORIES(PERFETTO_CATEGORY(cat1),
                           PERFETTO_CATEGORY(cat2),
                           PERFETTO_CATEGORY(cat3),
                           PERFETTO_CATEGORY(cat4),
                           PERFETTO_CATEGORY(cat5),
                           PERFETTO_CATEGORY(cat6),
                           PERFETTO_CATEGORY(cat7),
                           PERFETTO_CATEGORY(cat8),
                           PERFETTO_CATEGORY(cat9),
                           PERFETTO_CATEGORY(foo));
PERFETTO_CATEGORY_STATIC_STORAGE();

namespace tracing_module {

void InitializeCategories() {
  PERFETTO_TRACK_EVENT_REGISTER();
}

void EmitTrackEvents() {
  TRACE_EVENT_BEGIN("cat1", "DisabledEventFromModule");
  TRACE_EVENT_END("cat1");
  TRACE_EVENT_BEGIN("cat4", "DisabledEventFromModule");
  TRACE_EVENT_END("cat4");
  TRACE_EVENT_BEGIN("cat9", "DisabledEventFromModule");
  TRACE_EVENT_END("cat9");
  TRACE_EVENT_BEGIN("foo", "FooEventFromModule");
  TRACE_EVENT_END("foo");
}

void FunctionWithOneTrackEvent() {
  TRACE_EVENT_BEGIN("cat1", "DisabledEventFromModule");
  // Simulates the non-tracing work of this function, which should take priority
  // over the above trace event in terms of instruction scheduling.
  puts("Hello");
}

}  // namespace tracing_module
