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

#define PERFETTO_CATEGORY_NAMESPACE perfetto_test_module

#include "perfetto/tracing/track_event.h"

PERFETTO_DEFINE_CATEGORIES("foo", "private");
PERFETTO_DECLARE_CATEGORIES();

namespace test_module {

void InitializeCategories() {
  PERFETTO_TRACK_EVENT_INITIALIZE();
}

void EmitTrackEvents() {
  TRACE_EVENT_BEGIN("foo", "EventFromModule");
  TRACE_EVENT_END("foo");
  TRACE_EVENT_BEGIN("private", "DisabledEventFromModule");
  TRACE_EVENT_END("private");
}

}  // namespace test_module
