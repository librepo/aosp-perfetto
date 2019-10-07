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

#include "perfetto/tracing/internal/api_integrationtest_module.h"

// This file is for checking that multiple sets of trace event categories can be
// combined into the same program.
#define PERFETTO_CATEGORY_NAMESPACE perfetto_test_module

#include "perfetto/tracing/track_event.h"

PERFETTO_DEFINE_CATEGORIES("cat1",
                           "cat2",
                           "cat3",
                           "cat4",
                           "cat5",
                           "cat6",
                           "cat7",
                           "cat8",
                           "cat9",
                           "cat10",
                           "cat11",
                           "cat12",
                           "cat13",
                           "cat14",
                           "cat15",
                           "cat16",
                           "cat17",
                           "cat18",
                           "cat19",
                           "cat20",
                           "cat21",
                           "cat22",
                           "cat23",
                           "cat24",
                           "cat25",
                           "cat26",
                           "cat27",
                           "cat28",
                           "cat29",
                           "cat30",
                           "cat31",
                           "cat32",
                           "foo");
PERFETTO_DECLARE_CATEGORIES();

namespace test_module {

void InitializeCategories() {
  PERFETTO_TRACK_EVENT_INITIALIZE();
}

void EmitTrackEvents() {
  TRACE_EVENT_BEGIN("cat1", "DisabledEventFromModule");
  TRACE_EVENT_END("cat1");
  TRACE_EVENT_BEGIN("cat15", "DisabledEventFromModule");
  TRACE_EVENT_END("cat15");
  TRACE_EVENT_BEGIN("cat32", "DisabledEventFromModule");
  TRACE_EVENT_END("cat32");
  TRACE_EVENT_BEGIN("foo", "FooEventFromModule");
  TRACE_EVENT_END("foo");
}

}  // namespace test_module
