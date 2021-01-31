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

#ifndef INCLUDE_PERFETTO_TRACING_CTRACE_H_
#define INCLUDE_PERFETTO_TRACING_CTRACE_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Avoid size_t as creates 32-bit vs 64-bit ABI issues.

// IMHO This needs to be owned by the caller. The registry should point to
// the |instances| here (rather than owning array<atomic<uint8_t>>) keep this
// updated as we start/stop.
struct ctrace_category {
  uint32_t instances;  // One bit per active instance.
  const char* name;
  // TODO other stuff, e.g. tags. Didn't bother for now.
};

// Registers a list of categories.
// NOTE: This should be callable multiple times after initialization (or maybe
// we can enforce before). Some executables will have N independent sources
// all calling into this, without being aware of each other. This needs
// rethinking somehow the registry logic. See other notes in the commit message.
// Args: a pointer to an array of ctrace_category pointers. The last element
// needs to be NULL.
void ctrace_register_categories(struct ctrace_category** const);

#define CTRACE_API_VERSION 1
struct ctrace_init_args {
  // TODO dunno if this is the best way. Anyhow, we need some versioning to
  // know the ABI. This is to deal with the case where the version of the client
  // != version of the API.
  uint32_t api_version;
};
void ctrace_init(const struct ctrace_init_args*);

// The API that the BEGIN/END/INSTANT macros call.
// The wrapping macro must do the instance check and loop.
void ctrace_track_event_add(struct ctrace_category*,
                            uint32_t instance_idx,
                            int32_t event_type,
                            const char* event_name);

// TODO: too early for now, but here's a sketch. I was thikning that for
// debug arguments / untyped events (i.e. the equivalent of BEGIN1, BEGIN2) we
// could do a printf-like interface, which C people are very familiar with.
// Example:
// ctrace_track_event_add_fmt(&cat, "event",
//                            "arg1_name=%d arg2_name=%f", arg1_val, arg2_val);
// void ctrace_track_event_add_fmt(struct ctrace_category*, const char*
// event_name, const char* fmt, ...);

// Minimal consumer-side API. Not too important right now, just needed something
// for end-to-end testing.

struct ctrace_trace_config {
  uint32_t duration_ms;
  // TODO other args. We don't need a full copy of TraceConfig.proto, but at
  // least some minimal support for target file name and category list IMHO.
};

typedef void* ctrace_trace_session_handle;

ctrace_trace_session_handle ctrace_trace_start(
    const struct ctrace_trace_config*);
void ctrace_trace_stop(ctrace_trace_session_handle);

#ifdef __cplusplus
}
#endif

// -----------------------------------------------------------------------------
// Macros
// Everything starting with _UNDERSCORE is be private / impl details.
// -----------------------------------------------------------------------------

// Track-event-equivalent macros.

#define _CTRACE_TYPE_SLICE_BEGIN 1
#define _CTRACE_TYPE_SLICE_END 2

#define CTRACE_EVENT_BEGIN(cat, name)                                         \
  do {                                                                        \
    for (uint32_t _idx = 0, _msk = cat.instances; _msk; _idx++, _msk >>= 1) { \
      if (!(_msk & 1))                                                        \
        continue;                                                             \
      ctrace_track_event_add(&cat, _idx, _CTRACE_TYPE_SLICE_BEGIN, name);     \
    }                                                                         \
  } while (0)

#define CTRACE_EVENT_END(cat, name)                                           \
  do {                                                                        \
    for (uint32_t _idx = 0, _msk = cat.instances; _msk; _idx++, _msk >>= 1) { \
      if (!(_msk & 1))                                                        \
        continue;                                                             \
      ctrace_track_event_add(&cat, _idx, _CTRACE_TYPE_SLICE_END, name);       \
    }                                                                         \
  } while (0)

// Category definition macros

// The macro below do the following:
//
// User code:
//   #define MY_CATEGORIES(C) \
//     C(cat1) \
//     C(cat2)
//   CTRACE_DEFINE_CATEGORIES(MY_CATEGORIES)
//
// Expanded code:
//   Declarations:
//     extern struct ctrace_category* catlist[];
//     extern struct ctrace_category cat1, cat2, *_unused_7;
//
//  Definitions:
//   struct ctrace_category
//       cat1 = {0, "cat1"},
//       cat2 = {0, "cat2"},
//       *_unused_7;   (this is just to deal with trailing comma).
//
//   struct ctrace_category* catlist[] = {&cat1, &cat2, ((void*)0) };

#define _CTRACE_CONCAT(a, b) a##b
#define _CTRACE_UNUSED_UNIQUE(x) _CTRACE_CONCAT(_unused_, x)
#define _CTRACE_UNUSED() _CTRACE_UNUSED_UNIQUE(__LINE__)
#define _CTRACE_GEN_ECHO_COMMA(name) name,
#define _CTRACE_GEN_PTR_COMMA(name) &name,
#define _CTRACE_GEN_CAT_VAR(name) name = {0u, #name},

#define _CTRACE_GEN_CAT_DECLARATIONS(DEF)   \
  extern struct ctrace_category* catlist[]; \
  extern struct ctrace_category DEF(_CTRACE_GEN_ECHO_COMMA) * _CTRACE_UNUSED()

#define _CTRACE_GEN_CAT_DEFINITIONS(DEF) \
  struct ctrace_category DEF(_CTRACE_GEN_CAT_VAR) * _CTRACE_UNUSED()

#define CTRACE_DEFINE_CATEGORIES(DEF) \
  _CTRACE_GEN_CAT_DECLARATIONS(DEF);  \
  _CTRACE_GEN_CAT_DEFINITIONS(DEF);   \
  struct ctrace_category* catlist[] = {DEF(_CTRACE_GEN_PTR_COMMA) NULL};

#endif  // INCLUDE_PERFETTO_TRACING_CTRACE_H_
