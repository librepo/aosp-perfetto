/*
 * Copyright (C) 2021 The Android Open Source Project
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

#include <unistd.h>

#define MY_CATEGORIES(C) \
  C(cat1) \
  C(cat2)

CTRACE_DEFINE_CATEGORIES(MY_CATEGORIES)


int main() {

  struct ctrace_init_args init_args = { .api_version = CTRACE_API_VERSION };
  ctrace_init(&init_args);
  ctrace_register_categories(&catlist[0]);

  struct ctrace_trace_config cfg  = {
    .duration_ms = 0,  // Explicit stop. Also we don't have a wait() yet.
  };

  // This code is supposed to generate a valid trace that looks like
  // https://screenshot.googleplex.com/99cvjbnZXc9AmnQ .

  ctrace_trace_session_handle handle = ctrace_trace_start(&cfg);
  for (int i = 0; i < 3; i++) {
    CTRACE_EVENT_BEGIN(cat1, "event 1");
    usleep(1000);
    CTRACE_EVENT_BEGIN(cat2, "event 2");

    usleep(10000);

    CTRACE_EVENT_END(cat2, "event 2");
    usleep(1000);
    CTRACE_EVENT_END(cat1, "event 1");

    usleep(10000);
  }
  ctrace_trace_stop(handle);
}
