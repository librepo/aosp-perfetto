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
  // One bit per active instance.
  // TODO: conflicted between this and a "one byte per category" array, which
  // is more cache compact. The latter would look like an outer struct which
  // has an array of ctrace_category pointer and a uint8_t[] bitmap (similar to
  // the C++ registery state_storage_). But then it means another conceptual
  // layer, i.e. the C++ registry needs to refer to a a list of "C registries"
  // each containing a bitmap and a variable number of N ctrace_category-s.
  // The only advantage would be cache-hotness of the if tracing-enabled check,
  // as all the category bits would be next to each other in the same cache line
  // rather than spread in one-variable-per-category. At the same time, I am not
  // sure how much it matters.
  uint32_t instances;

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
// The wrapping macro must do the is-enabled check and for-each-instance loop.
void ctrace_track_event_add(struct ctrace_category*,
                            uint32_t instance_idx,
                            int32_t event_type,  // BEGIN, END, INSTANT, ...
                            const char* event_name);

// TODO: too early for now, but here's a sketch. I was thikning that for
// debug arguments / untyped events (i.e. the equivalent of BEGIN1, BEGIN2) we
// could do a var-args printf-like interface, which C people are very familiar
// with. Example:
// ctrace_track_event_add_fmt(&cat, "event",
//                            "arg1_name=%d arg2_name=%f", arg1_val, arg2_val);
// void ctrace_track_event_add_fmt(struct ctrace_category*, const char*
// event_name, const char* fmt, ...);

// --------------------------
// Minimal consumer-side API. Not too important right now, just needed something
// for end-to-end testing.
// --------------------------

struct ctrace_trace_config {
  uint32_t duration_ms;
  // TODO other args. We don't need a full copy of TraceConfig.proto, but at
  // least some minimal support for target file name and category list IMHO.
  //
  // For sure this could take a "bytes" argument for the binary TraceConfig
  // proto, although it would be a bit of a pain for people to use it.
  //
  // Maybe we could expose the "pass the .pbtx config string" (pbtx == the
  // textual thing that the UI generates, e.g. https://ghostbin.co/paste/mfgpo).
  // The only thing that worries me there, is that that one is more prone to
  // breakages if we rename fields or delete them completely, as it would turn
  // them into parsing errors. But maybe it's a good tradeoff, as long as we
  // document it? Let's discuss.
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
//    extern struct ctrace_category* catlist[];
//    extern struct ctrace_category cat1, cat2, * _unused_7;
//    enum { CAT_IDX_cat1, CAT_IDX_cat2, _CTRACE_NUM_CATS };
//
//  Definitions:
//   struct ctrace_category cat1 = {0, "cat1"},
//                          cat2 = {0, "cat2"},
//                          * _unused_7;   // just for trailing comma.
//
//   struct ctrace_category* catlist[] = {&cat1, &cat2, NULL };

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

#define _CTRACE_GEN_ENUM(name) _CTRACE_CONCAT(CAT_IDX_, name),
#define _CTRACE_GEN_CAT_INDEXES(DEF) \
  enum { DEF(_CTRACE_GEN_ENUM) _CTRACE_NUM_CATS }

#define CTRACE_DEFINE_CATEGORIES(DEF) \
  _CTRACE_GEN_CAT_INDEXES(DEF);       \
  _CTRACE_GEN_CAT_DECLARATIONS(DEF);  \
  _CTRACE_GEN_CAT_DEFINITIONS(DEF);   \
  struct ctrace_category* catlist[] = {DEF(_CTRACE_GEN_PTR_COMMA) NULL};

#endif  // INCLUDE_PERFETTO_TRACING_CTRACE_H_
