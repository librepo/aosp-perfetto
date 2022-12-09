/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_PUBLIC_TE_MACROS_H_
#define INCLUDE_PERFETTO_PUBLIC_TE_MACROS_H_

#include "perfetto/public/pb_utils.h"
#include "perfetto/public/track_event.h"

// This header defines the PERFETTO_TE macros and it possible params (at the end
// of the file). The rest of the file contains internal implementation details
// of the macros, which are subject to change at any time.
//
// The macro can be expanded into two different implementations (based on the
// parameters):
// * The high level (HL) one, which makes fewer ABI calls and serializes most of
//   the protobufs in the library itself.
// * The low level (LL) one, which manually iterates the active instances and
//   allows the user to serialize most of the protobufs.
//
// Implementation details:
//
// The macros have been tested on GCC, clang and MSVC. The MSVC traditional
// preprocessor behaves slightly differently (see
// https://learn.microsoft.com/en-us/cpp/preprocessor/preprocessor-experimental-overview)
// so it sometimes requires an extra level of indirection with an intermediate
// macro.
//
// The header is not technically C99 or C++11 standard compliant for a single
// reason: sometimes `...` receives zero arguments (this has been relaxed in the
// post 2020 standards). Despite this, the header never uses __VA_ARGS__ when
// it would expand to zero arguments, because the behavior is compiler
// dependent.

#if defined(__GNUC__)
#pragma GCC system_header
#endif

#define PERFETTO_I_NOP(...)

#define PERFETTO_I_TE_EXPAND_PARAMS__(...) __VA_ARGS__
#define PERFETTO_I_TE_EXPAND_PARAMS_(PARAMS) \
  PERFETTO_I_TE_EXPAND_PARAMS__ PARAMS
#define PERFETTO_I_TE_ADD_IDX(PARAMS, IDX) \
  PERFETTO_I_TE_EXPAND_PARAMS_(PARAMS), IDX
#define PERFETTO_I_TE_EXPAND_CALL_(MACRO, PARAMS) MACRO PARAMS
#define PERFETTO_I_TE_EXPAND_CALL(MACRO, PARAM) \
  PERFETTO_I_TE_EXPAND_CALL_(MACRO, (PARAM))

#define PERFETTO_I_TE_EXPAND(MACRO, PARAM, IDX) \
  PERFETTO_I_TE_EXPAND_CALL(MACRO, PERFETTO_I_TE_ADD_IDX(PARAM, IDX))

#define PERFETTO_I_TE_HL_PARAM_DECLARE(REQ, P, A, B, C, D, E, F, G, H, IDX) \
  A(P, IDX)
#define PERFETTO_I_TE_HL_PARAM_EXTRA(REQ, P, A, B, C, D, E, F, G, H, IDX) \
  B(P, IDX)

// -------------------------------------
// Macros used for the HL implementation
// -------------------------------------

// COUNTER macros

#define PERFETTO_I_TE_HL_COUNTER_DECLARE(C, IDX)      \
  struct PerfettoTeHlExtraCounter perfetto_i_counter; \
  int32_t perfetto_i_type = PERFETTO_TE_TYPE_COUNTER;
#define PERFETTO_I_TE_HL_INT_COUNTER_EXTRA(C, IDX)                            \
  do {                                                                        \
    perfetto_i_counter.header.type = PERFETTO_TE_HL_EXTRA_TYPE_INT64_COUNTER; \
    perfetto_i_counter.header.next = perfetto_i_extra_data;                   \
    perfetto_i_counter.value.int64_value = (C);                               \
    perfetto_i_extra_data = &perfetto_i_counter.header;                       \
  } while (0)
#define PERFETTO_I_TE_HL_DOUBLE_COUNTER_EXTRA(C, IDX)                          \
  do {                                                                         \
    perfetto_i_counter.header.type = PERFETTO_TE_HL_EXTRA_TYPE_DOUBLE_COUNTER; \
    perfetto_i_counter.header.next = perfetto_i_extra_data;                    \
    perfetto_i_counter.value.double_value = (C);                               \
    perfetto_i_extra_data = &perfetto_i_counter.header;                        \
  } while (0)

// SLICE_BEGIN macros

#define PERFETTO_I_TE_HL_SLICE_BEGIN_DECLARE(NAME, IDX) \
  int32_t perfetto_i_type = PERFETTO_TE_TYPE_SLICE_BEGIN;
#define PERFETTO_I_TE_HL_SLICE_BEGIN_EXTRA(NAME, IDX) perfetto_i_name = (NAME)

// SLICE_END macros

#define PERFETTO_I_TE_HL_SLICE_END_DECLARE(NAME, IDX) \
  int32_t perfetto_i_type = PERFETTO_TE_TYPE_SLICE_END;

// INSTANT macros

#define PERFETTO_I_TE_HL_INSTANT_DECLARE(NAME, IDX) \
  int32_t perfetto_i_type = PERFETTO_TE_TYPE_INSTANT;
#define PERFETTO_I_TE_HL_INSTANT_EXTRA(NAME, IDX) perfetto_i_name = (NAME)

// TIMESTAMP macros

#define PERFETTO_I_TE_HL_TIMESTAMP_DECLARE(T, IDX) \
  struct PerfettoTeHlExtraTimestamp perfetto_i_timestamp;
#define PERFETTO_I_TE_HL_TIMESTAMP_EXTRA(T, IDX)                            \
  do {                                                                      \
    perfetto_i_timestamp.header.type = PERFETTO_TE_HL_EXTRA_TYPE_TIMESTAMP; \
    perfetto_i_timestamp.header.next = perfetto_i_extra_data;               \
    perfetto_i_timestamp.timestamp = (T);                                   \
    perfetto_i_extra_data = &perfetto_i_timestamp.header;                   \
  } while (0)

// REGISTERED_TRACK macros

#define PERFETTO_I_TE_HL_REGISTERED_TRACK_DECLARE(T, IDX) \
  struct PerfettoTeHlExtraRegisteredTrack perfetto_i_track;
#define PERFETTO_I_TE_HL_REGISTERED_TRACK_EXTRA(T, IDX)                        \
  do {                                                                         \
    perfetto_i_track.header.type = PERFETTO_TE_HL_EXTRA_TYPE_REGISTERED_TRACK; \
    perfetto_i_track.header.next = perfetto_i_extra_data;                      \
    perfetto_i_track.track = &(T)->impl;                                       \
    perfetto_i_extra_data = &perfetto_i_track.header;                          \
  } while (0)

// DYNAMIC_CATEGORY_STRING macros

#define PERFETTO_I_TE_HL_DYNAMIC_CATEGORY_STRING_DECLARE(S, IDX) \
  struct PerfettoTeCategory perfetto_i_cat;                      \
  struct PerfettoTeCategory* perfetto_i_cats;                    \
  struct PerfettoTeCategoryGroup perfetto_i_group;               \
  struct PerfettoTeHlExtraDynamicCategory perfetto_i_extra_cat;
#define PERFETTO_I_TE_HL_DYNAMIC_CATEGORY_STRING_EXTRA(S, IDX) \
  do {                                                         \
    perfetto_i_extra_cat.header.type =                         \
        PERFETTO_TE_HL_EXTRA_TYPE_DYNAMIC_CATEGORY;            \
    perfetto_i_extra_cat.header.next = perfetto_i_extra_data;  \
    perfetto_i_extra_cat.cat = &perfetto_i_group;              \
    perfetto_i_group.cats = &perfetto_i_cats;                  \
    perfetto_i_group.n_cats = 1;                               \
    perfetto_i_cats = &perfetto_i_cat;                         \
    perfetto_i_cat.name = (S);                                 \
    perfetto_i_cat.desc = PERFETTO_NULLPTR;                    \
    perfetto_i_cat.num_tags = 0;                               \
    perfetto_i_cat.tags = PERFETTO_NULLPTR;                    \
    perfetto_i_extra_data = &perfetto_i_extra_cat.header;      \
  } while (0)

// ARG macros

#define PERFETTO_I_TE_ARG_CALL(MACRO, ARGS) MACRO ARGS
#define PERFETTO_I_TE_ARG_EXTRACT_NAME(NAME, VALUE) NAME
#define PERFETTO_I_TE_ARG_EXTRACT_VALUE(NAME, VALUE) VALUE
#define PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE) \
  PERFETTO_I_TE_ARG_CALL(PERFETTO_I_TE_ARG_EXTRACT_NAME, NAME_AND_VALUE)
#define PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE) \
  PERFETTO_I_TE_ARG_CALL(PERFETTO_I_TE_ARG_EXTRACT_VALUE, NAME_AND_VALUE)

#define PERFETTO_I_TE_HL_ARG_DECLARE(NAME_AND_VALUE, IDX) \
  struct PerfettoTeHlExtraDebugArg perfetto_i_arg_##IDX;
#define PERFETTO_I_TE_HL_ARG_BOOL_EXTRA(NAME_AND_VALUE, IDX)            \
  do {                                                                  \
    perfetto_i_arg_##IDX.header.type =                                  \
        PERFETTO_TE_HL_EXTRA_TYPE_DEBUG_ARG_BOOL;                       \
    perfetto_i_arg_##IDX.header.next = perfetto_i_extra_data;           \
    perfetto_i_arg_##IDX.name = PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE); \
    perfetto_i_arg_##IDX.value.bool_value =                             \
        PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE);                        \
    perfetto_i_extra_data = &perfetto_i_arg_##IDX.header;               \
  } while (0)

#define PERFETTO_I_TE_HL_ARG_UINT64_EXTRA(NAME_AND_VALUE, IDX)          \
  do {                                                                  \
    perfetto_i_arg_##IDX.header.type =                                  \
        PERFETTO_TE_HL_EXTRA_TYPE_DEBUG_ARG_UINT64;                     \
    perfetto_i_arg_##IDX.header.next = perfetto_i_extra_data;           \
    perfetto_i_arg_##IDX.name = PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE); \
    perfetto_i_arg_##IDX.value.uint64_value =                           \
        PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE);                        \
    perfetto_i_extra_data = &perfetto_i_arg_##IDX.header;               \
  } while (0)

#define PERFETTO_I_TE_HL_ARG_INT64_EXTRA(NAME_AND_VALUE, IDX)           \
  do {                                                                  \
    perfetto_i_arg_##IDX.header.type =                                  \
        PERFETTO_TE_HL_EXTRA_TYPE_DEBUG_ARG_INT64;                      \
    perfetto_i_arg_##IDX.header.next = perfetto_i_extra_data;           \
    perfetto_i_arg_##IDX.name = PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE); \
    perfetto_i_arg_##IDX.value.int64_value =                            \
        PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE);                        \
    perfetto_i_extra_data = &perfetto_i_arg_##IDX.header;               \
  } while (0)

#define PERFETTO_I_TE_HL_ARG_DOUBLE_EXTRA(NAME_AND_VALUE, IDX)          \
  do {                                                                  \
    perfetto_i_arg_##IDX.header.type =                                  \
        PERFETTO_TE_HL_EXTRA_TYPE_DEBUG_ARG_DOUBLE;                     \
    perfetto_i_arg_##IDX.header.next = perfetto_i_extra_data;           \
    perfetto_i_arg_##IDX.name = PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE); \
    perfetto_i_arg_##IDX.value.double_value =                           \
        PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE);                        \
    perfetto_i_extra_data = &perfetto_i_arg_##IDX.header;               \
  } while (0)

#define PERFETTO_I_TE_ARG_HL_STRING_EXTRA(NAME_AND_VALUE, IDX)          \
  do {                                                                  \
    perfetto_i_arg_##IDX.header.type =                                  \
        PERFETTO_TE_HL_EXTRA_TYPE_DEBUG_ARG_STRING;                     \
    perfetto_i_arg_##IDX.header.next = perfetto_i_extra_data;           \
    perfetto_i_arg_##IDX.name = PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE); \
    perfetto_i_arg_##IDX.value.string_value =                           \
        PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE);                        \
    perfetto_i_extra_data = &perfetto_i_arg_##IDX.header;               \
  } while (0)

#define PERFETTO_I_TE_HL_ARG_POINTER_EXTRA(NAME_AND_VALUE, IDX)         \
  do {                                                                  \
    perfetto_i_arg_##IDX.header.type =                                  \
        PERFETTO_TE_HL_EXTRA_TYPE_DEBUG_ARG_POINTER;                    \
    perfetto_i_arg_##IDX.header.next = perfetto_i_extra_data;           \
    perfetto_i_arg_##IDX.name = PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE); \
    perfetto_i_arg_##IDX.value.pointer_value = PERFETTO_STATIC_CAST(    \
        uintptr_t, PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE));            \
    perfetto_i_extra_data = &perfetto_i_arg_##IDX.header;               \
  } while (0)

// FLOW macros

#define PERFETTO_I_TE_HL_FLOW_DECLARE(FLOW, IDX) \
  struct PerfettoTeHlExtraFlow perfetto_i_flow_##IDX;
#define PERFETTO_I_TE_HL_FLOW_EXTRA(FLOW, IDX)                          \
  do {                                                                  \
    struct PerfettoTeFlow perfetto_i_flow_id = (FLOW);                  \
    perfetto_i_flow_##IDX.header.type = PERFETTO_TE_HL_EXTRA_TYPE_FLOW; \
    perfetto_i_flow_##IDX.header.next = perfetto_i_extra_data;          \
    perfetto_i_flow_##IDX.id = perfetto_i_flow_id.id;                   \
    perfetto_i_extra_data = &perfetto_i_flow_##IDX.header;              \
  } while (0)

#define PERFETTO_I_TE_HL_TERMINATING_FLOW_EXTRA(FLOW, IDX)     \
  do {                                                         \
    struct PerfettoTeFlow perfetto_i_flow_id = (FLOW);         \
    perfetto_i_flow_##IDX.header.type =                        \
        PERFETTO_TE_HL_EXTRA_TYPE_TERMINATING_FLOW;            \
    perfetto_i_flow_##IDX.header.next = perfetto_i_extra_data; \
    perfetto_i_flow_##IDX.id = perfetto_i_flow_id.id;          \
    perfetto_i_extra_data = &perfetto_i_flow_##IDX.header;     \
  } while (0)

#define PERFETTO_I_TE_HL_FLUSH_DECLARE(ARG, IDX) \
  struct PerfettoTeHlExtra perfetto_i_flush;
#define PERFETTO_I_TE_HL_FLUSH_EXTRA(ARG, IDX)               \
  do {                                                       \
    perfetto_i_flush.type = PERFETTO_TE_HL_EXTRA_TYPE_FLUSH; \
    perfetto_i_flush.next = perfetto_i_extra_data;           \
    perfetto_i_extra_data = &perfetto_i_flush;               \
  } while (0)

// The skeleton of the high level tracing macro.
#define PERFETTO_I_TE_HL_SKEL(CAT, PARAM1, PARAM2, PARAM3, PARAM4)        \
  do {                                                                    \
    if (PERFETTO_UNLIKELY(                                                \
            atomic_load_explicit((CAT).enabled, memory_order_relaxed))) { \
      const char* perfetto_i_name = PERFETTO_NULLPTR;                     \
      struct PerfettoTeHlExtra* perfetto_i_extra_data = PERFETTO_NULLPTR; \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_HL_PARAM_DECLARE, PARAM1, 1)     \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_HL_PARAM_DECLARE, PARAM2, 2)     \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_HL_PARAM_DECLARE, PARAM3, 3)     \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_HL_PARAM_DECLARE, PARAM4, 4)     \
                                                                          \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_HL_PARAM_EXTRA, PARAM1, 1);      \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_HL_PARAM_EXTRA, PARAM2, 2);      \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_HL_PARAM_EXTRA, PARAM3, 3);      \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_HL_PARAM_EXTRA, PARAM4, 4);      \
      PerfettoTeHlEmitImpl((CAT).impl, perfetto_i_type, perfetto_i_name,  \
                           perfetto_i_extra_data);                        \
    }                                                                     \
  } while (0)

// -------------------------------------
// Macros used for the LL implementation
// -------------------------------------

// NAMED_TRACK macros
#define PERFETTO_I_TE_NAMED_TRACK_CALL(MACRO, ARGS) MACRO ARGS
#define PERFETTO_I_TE_NAMED_TRACK_EXTRACT_NAME(NAME, ID, PARENT) NAME
#define PERFETTO_I_TE_NAMED_TRACK_EXTRACT_ID(NAME, ID, PARENT) ID
#define PERFETTO_I_TE_NAMED_TRACK_EXTRACT_PARENT(NAME, ID, PARENT) PARENT
#define PERFETTO_I_TE_NAMED_TRACK_NAME(PARAMS) \
  PERFETTO_I_TE_NAMED_TRACK_CALL(PERFETTO_I_TE_NAMED_TRACK_EXTRACT_NAME, PARAMS)
#define PERFETTO_I_TE_NAMED_TRACK_ID(PARAMS) \
  PERFETTO_I_TE_NAMED_TRACK_CALL(PERFETTO_I_TE_NAMED_TRACK_EXTRACT_ID, PARAMS)
#define PERFETTO_I_TE_NAMED_TRACK_PARENT(PARAMS)                           \
  PERFETTO_I_TE_NAMED_TRACK_CALL(PERFETTO_I_TE_NAMED_TRACK_EXTRACT_PARENT, \
                                 PARAMS)

#define PERFETTO_I_TE_LL_NAMED_TRACK_OUTSIDE_FOR_DECL(PARAMS, IDX)     \
  uint64_t perfetto_i_track_uuid =                                     \
      PerfettoTeNamedTrackUuid(PERFETTO_I_TE_NAMED_TRACK_NAME(PARAMS), \
                               PERFETTO_I_TE_NAMED_TRACK_ID(PARAMS),   \
                               PERFETTO_I_TE_NAMED_TRACK_PARENT(PARAMS));
#define PERFETTO_I_TE_LL_NAMED_TRACK_INSIDE_FOR_CODE(PARAMS, IDX)           \
  if (!PerfettoTeLlTrackSeen(perfetto_i_te_ctx.impl.incr,                   \
                             perfetto_i_track_uuid)) {                      \
    struct PerfettoPbMsgWriter perfetto_i_writer =                          \
        PerfettoTeLlNewPacket(&perfetto_i_te_ctx);                          \
    struct PerfettoPbMsg perfetto_i_trace_packet;                           \
    PerfettoPbMsgInit(&perfetto_i_trace_packet, &perfetto_i_writer);        \
                                                                            \
    PerfettoTeLlWriteTimestamp(&perfetto_i_trace_packet, &perfetto_i_tts,   \
                               perfetto_i_te_ctx.impl.tls,                  \
                               perfetto_i_te_ctx.impl.incr);                \
                                                                            \
    PerfettoPbMsgAppendType0Field(                                          \
        &perfetto_i_trace_packet,                                           \
        PERFETTO_I_PROTOS_TRACE_PACKET_SEQUENCE_FLAGS,                      \
        2 /*needs incremental state*/);                                     \
                                                                            \
    {                                                                       \
      struct PerfettoPbMsg perfetto_i_td;                                   \
      PerfettoPbMsgBeginNested(                                             \
          &perfetto_i_trace_packet, &perfetto_i_td,                         \
          PERFETTO_I_PROTOS_TRACE_PACKET_TRACK_DESCRIPTOR);                 \
      PerfettoTeNamedTrackFillDesc(                                         \
          &perfetto_i_td, PERFETTO_I_TE_NAMED_TRACK_NAME(PARAMS),           \
          PERFETTO_I_TE_NAMED_TRACK_ID(PARAMS),                             \
          PERFETTO_I_TE_NAMED_TRACK_PARENT(PARAMS), perfetto_i_track_uuid); \
      PerfettoPbMsgEndNested(&perfetto_i_trace_packet);                     \
    }                                                                       \
                                                                            \
    PerfettoTeLlFinishPacket(&perfetto_i_te_ctx, &perfetto_i_trace_packet); \
  }
#define PERFETTO_I_TE_LL_NAMED_TRACK_TE_CODE(PARAMS, IDX)                 \
  PerfettoPbMsgAppendType0Field(&perfetto_i_te_msg,                       \
                                PERFETTO_I_PROTOS_TRACK_EVENT_TRACK_UUID, \
                                perfetto_i_track_uuid)

// REGISTERED_TRACK macros

#define PERFETTO_I_TE_LL_REGISTERED_TRACK_OUTSIDE_FOR_DECL(T, IDX) \
  struct PerfettoTeRegisteredTrack* perfetto_i_track = (T);
#define PERFETTO_I_TE_LL_REGISTERED_TRACK_INSIDE_FOR_CODE(T, IDX)           \
  if (!PerfettoTeLlTrackSeen(perfetto_i_te_ctx.impl.incr,                   \
                             perfetto_i_track->impl.uuid)) {                \
    struct PerfettoPbMsgWriter perfetto_i_writer =                          \
        PerfettoTeLlNewPacket(&perfetto_i_te_ctx);                          \
    struct PerfettoPbMsg perfetto_i_trace_packet;                           \
    PerfettoPbMsgInit(&perfetto_i_trace_packet, &perfetto_i_writer);        \
                                                                            \
    PerfettoTeLlWriteTimestamp(&perfetto_i_trace_packet, &perfetto_i_tts,   \
                               perfetto_i_te_ctx.impl.tls,                  \
                               perfetto_i_te_ctx.impl.incr);                \
    PerfettoPbMsgAppendType0Field(                                          \
        &perfetto_i_trace_packet,                                           \
        PERFETTO_I_PROTOS_TRACE_PACKET_SEQUENCE_FLAGS,                      \
        perfetto_i_tts.clock_id);                                           \
                                                                            \
    {                                                                       \
      struct PerfettoPbMsg perfetto_i_td;                                   \
      PerfettoPbMsgBeginNested(                                             \
          &perfetto_i_trace_packet, &perfetto_i_td,                         \
          PERFETTO_I_PROTOS_TRACE_PACKET_TRACK_DESCRIPTOR);                 \
      PerfettoPbMsgAppendBytes(&perfetto_i_td,                              \
                               perfetto_i_track->impl.descriptor,           \
                               perfetto_i_track->impl.descriptor_size);     \
      PerfettoPbMsgEndNested(&perfetto_i_trace_packet);                     \
    }                                                                       \
                                                                            \
    PerfettoTeLlFinishPacket(&perfetto_i_te_ctx, &perfetto_i_trace_packet); \
  }
#define PERFETTO_I_TE_LL_REGISTERED_TRACK_TE_CODE(T, IDX)                 \
  PerfettoPbMsgAppendType0Field(&perfetto_i_te_msg,                       \
                                PERFETTO_I_PROTOS_TRACK_EVENT_TRACK_UUID, \
                                perfetto_i_track->impl.uuid)

// DYNAMIC_CATEGORY_STRING macros

#define PERFETTO_I_TE_LL_DYN_CAT_STRING_OUTSIDE_FOR_DECL(STRING, IDX) \
  struct PerfettoTeCategory perfetto_i_dyn_cat;                       \
  struct PerfettoTeCategory* perfetto_i_dyn_cats;                     \
  struct PerfettoTeCategoryGroup perfetto_i_dyn_cat_group;
#define PERFETTO_I_TE_LL_DYN_CAT_STRING_INSIDE_FOR_CODE(STRING, IDX) \
  perfetto_i_dyn_cat_group.cats = &perfetto_i_dyn_cats;              \
  perfetto_i_dyn_cat_group.n_cats = 1;                               \
  perfetto_i_dyn_cats = &perfetto_i_dyn_cat;                         \
  perfetto_i_dyn_cat.name = (STRING);                                \
  perfetto_i_dyn_cat.desc = PERFETTO_NULLPTR;                        \
  perfetto_i_dyn_cat.num_tags = 0;                                   \
  perfetto_i_dyn_cat.tags = PERFETTO_NULLPTR;                        \
  if (!PerfettoTeLlDynCatEnabled(&perfetto_i_te_ctx,                 \
                                 &perfetto_i_dyn_cat_group)) {       \
    continue;                                                        \
  }
#define PERFETTO_I_TE_LL_DYN_CAT_STRING_TE_CODE(STRING, IDX)                 \
  PerfettoTeLlWriteDynamicCat(&perfetto_i_te_msg, &perfetto_i_dyn_cat_group, \
                              perfetto_i_type);

// TIMESTAMP macros

#define PERFETTO_I_TE_LL_TIMESTAMP_OUTSIDE_FOR_CODE(TS, IDX) \
  do {                                                       \
    perfetto_i_tts = (TS);                                   \
    perfetto_i_timestamp_set = true;                         \
  } while (0)

// COUNTER macros

#define PERFETTO_I_TE_LL_INT_COUNTER_OUTSIDE_FOR_DECL(C, IDX) \
  int32_t perfetto_i_type = PERFETTO_TE_TYPE_COUNTER;         \
  int64_t perfetto_i_int_counter_value = C;
#define PERFETTO_I_TE_LL_DOUBLE_COUNTER_OUTSIDE_FOR_DECL(C, IDX) \
  int32_t perfetto_i_type = PERFETTO_TE_TYPE_COUNTER;            \
  double perfetto_i_double_counter_value = C;
#define PERFETTO_I_TE_LL_INT_COUNTER_TE_CODE(C, IDX)                   \
  PerfettoPbMsgAppendType0Field(                                       \
      &perfetto_i_te_msg, PERFETTO_I_PROTOS_TRACK_EVENT_COUNTER_VALUE, \
      PerfettoPbZigZagEncode64(perfetto_i_int_counter_value));
#define PERFETTO_I_TE_LL_DOUBLE_COUNTER_TE_CODE(C, IDX)                       \
  PerfettoPbMsgAppendDoubleField(                                             \
      &perfetto_i_te_msg, PERFETTO_I_PROTOS_TRACK_EVENT_DOUBLE_COUNTER_VALUE, \
      perfetto_i_double_counter_value);

// SLICE_BEGIN macros

#define PERFETTO_I_TE_LL_SLICE_BEGIN_OUTSIDE_FOR_DECL(NAME, IDX) \
  int32_t perfetto_i_type = PERFETTO_TE_TYPE_SLICE_BEGIN;        \
  const char* perfetto_i_name = NAME;                            \
  uint64_t perfetto_i_name_iid;
#define PERFETTO_I_TE_LL_SLICE_BEGIN_INTERN_CODE(NAME, IDX)     \
  perfetto_i_name_iid = PerfettoTeLlInternEventName(            \
      perfetto_i_te_ctx.impl.incr, &perfetto_i_trace_packet,    \
      &perfetto_i_te_interned, &perfetto_i_te_interned_started, \
      perfetto_i_name)
#define PERFETTO_I_TE_LL_SLICE_BEGIN_TE_CODE(NAME, IDX) \
  PerfettoTeLlWriteInternedEventName(&perfetto_i_te_msg, perfetto_i_name_iid)

// SLICE_END macros

#define PERFETTO_I_TE_LL_SLICE_END_OUTSIDE_FOR_DECL(NAME, IDX) \
  int32_t perfetto_i_type = PERFETTO_TE_TYPE_SLICE_END;

// INSTANT macros

#define PERFETTO_I_TE_LL_INSTANT_OUTSIDE_FOR_DECL(NAME, IDX) \
  int32_t perfetto_i_type = PERFETTO_TE_TYPE_INSTANT;        \
  const char* perfetto_i_name = NAME;                        \
  uint64_t perfetto_i_name_iid;

#define PERFETTO_I_TE_LL_INSTANT_INTERN_CODE(NAME, IDX)         \
  perfetto_i_name_iid = PerfettoTeLlInternEventName(            \
      perfetto_i_te_ctx.impl.incr, &perfetto_i_trace_packet,    \
      &perfetto_i_te_interned, &perfetto_i_te_interned_started, \
      perfetto_i_name)

#define PERFETTO_I_TE_LL_INSTANT_TE_CODE(NAME, IDX) \
  PerfettoTeLlWriteInternedEventName(&perfetto_i_te_msg, perfetto_i_name_iid)

// ARG macros
#define PERFETTO_I_TE_LL_ARG_INTERN(NAME_AND_VALUE, IDX)        \
  perfetto_i_dbg_arg_iid_##IDX = PerfettoTeLlInternDbgArgName(  \
      perfetto_i_te_ctx.impl.incr, &perfetto_i_trace_packet,    \
      &perfetto_i_te_interned, &perfetto_i_te_interned_started, \
      perfetto_i_dbg_arg_name_##IDX);

#define PERFETTO_I_TE_LL_ARG_BOOL_OUTSIDE_FOR_DECL(NAME_AND_VALUE, IDX) \
  const char* perfetto_i_dbg_arg_name_##IDX =                           \
      PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE);                           \
  bool perfetto_i_dbg_arg_value_##IDX =                                 \
      PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE);                          \
  uint64_t perfetto_i_dbg_arg_iid_##IDX;
#define PERFETTO_I_TE_LL_ARG_BOOL_TE_CODE(NAME_AND_VALUE, IDX)                 \
  do {                                                                         \
    struct PerfettoPbMsg perfetto_i_dbg_ann;                                   \
    PerfettoPbMsgBeginNested(&perfetto_i_te_msg, &perfetto_i_dbg_ann,          \
                             PERFETTO_I_PROTOS_TRACK_EVENT_DEBUG_ANNOTATION);  \
    PerfettoPbMsgAppendType0Field(&perfetto_i_dbg_ann,                         \
                                  PERFETTO_I_PROTOS_DEBUG_ANNOTATION_NAME_IID, \
                                  perfetto_i_dbg_arg_iid_##IDX);               \
    PerfettoPbMsgAppendType0Field(                                             \
        &perfetto_i_dbg_ann, PERFETTO_I_PROTOS_DEBUG_ANNOTATION_BOOL_VALUE,    \
        perfetto_i_dbg_arg_value_##IDX);                                       \
    PerfettoPbMsgEndNested(&perfetto_i_te_msg);                                \
  } while (0)

#define PERFETTO_I_TE_LL_ARG_UINT64_OUTSIDE_FOR_DECL(NAME_AND_VALUE, IDX) \
  const char* perfetto_i_dbg_arg_name_##IDX =                             \
      PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE);                             \
  uint64_t perfetto_i_dbg_arg_value_##IDX =                               \
      PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE);                            \
  uint64_t perfetto_i_dbg_arg_iid_##IDX;
#define PERFETTO_I_TE_LL_ARG_UINT64_TE_CODE(NAME_AND_VALUE, IDX)               \
  do {                                                                         \
    struct PerfettoPbMsg perfetto_i_dbg_ann;                                   \
    PerfettoPbMsgBeginNested(&perfetto_i_te_msg, &perfetto_i_dbg_ann,          \
                             PERFETTO_I_PROTOS_TRACK_EVENT_DEBUG_ANNOTATION);  \
    PerfettoPbMsgAppendType0Field(&perfetto_i_dbg_ann,                         \
                                  PERFETTO_I_PROTOS_DEBUG_ANNOTATION_NAME_IID, \
                                  perfetto_i_dbg_arg_iid_##IDX);               \
    PerfettoPbMsgAppendType0Field(                                             \
        &perfetto_i_dbg_ann, PERFETTO_I_PROTOS_DEBUG_ANNOTATION_UINT_VALUE,    \
        perfetto_i_dbg_arg_value_##IDX);                                       \
    PerfettoPbMsgEndNested(&perfetto_i_te_msg);                                \
  } while (0)

#define PERFETTO_I_TE_LL_ARG_INT64_OUTSIDE_FOR_DECL(NAME_AND_VALUE, IDX) \
  const char* perfetto_i_dbg_arg_name_##IDX =                            \
      PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE);                            \
  int64_t perfetto_i_dbg_arg_value_##IDX =                               \
      PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE);                           \
  uint64_t perfetto_i_dbg_arg_iid_##IDX;
#define PERFETTO_I_TE_LL_ARG_INT64_TE_CODE(NAME_AND_VALUE, IDX)                \
  do {                                                                         \
    struct PerfettoPbMsg perfetto_i_dbg_ann;                                   \
    PerfettoPbMsgBeginNested(&perfetto_i_te_msg, &perfetto_i_dbg_ann,          \
                             PERFETTO_I_PROTOS_TRACK_EVENT_DEBUG_ANNOTATION);  \
    PerfettoPbMsgAppendType0Field(&perfetto_i_dbg_ann,                         \
                                  PERFETTO_I_PROTOS_DEBUG_ANNOTATION_NAME_IID, \
                                  perfetto_i_dbg_arg_iid_##IDX);               \
    PerfettoPbMsgAppendType0Field(                                             \
        &perfetto_i_dbg_ann, PERFETTO_I_PROTOS_DEBUG_ANNOTATION_INT_VALUE,     \
        PerfettoPbZigZagEncode64(perfetto_i_dbg_arg_value_##IDX));             \
    PerfettoPbMsgEndNested(&perfetto_i_te_msg);                                \
  } while (0)

#define PERFETTO_I_TE_LL_ARG_DOUBLE_OUTSIDE_FOR_DECL(NAME_AND_VALUE, IDX) \
  const char* perfetto_i_dbg_arg_name_##IDX =                             \
      PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE);                             \
  double perfetto_i_dbg_arg_value_##IDX =                                 \
      PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE);                            \
  uint64_t perfetto_i_dbg_arg_iid_##IDX;
#define PERFETTO_I_TE_LL_ARG_DOUBLE_TE_CODE(NAME_AND_VALUE, IDX)               \
  do {                                                                         \
    struct PerfettoPbMsg perfetto_i_dbg_ann;                                   \
    PerfettoPbMsgBeginNested(&perfetto_i_te_msg, &perfetto_i_dbg_ann,          \
                             PERFETTO_I_PROTOS_TRACK_EVENT_DEBUG_ANNOTATION);  \
    PerfettoPbMsgAppendType0Field(&perfetto_i_dbg_ann,                         \
                                  PERFETTO_I_PROTOS_DEBUG_ANNOTATION_NAME_IID, \
                                  perfetto_i_dbg_arg_iid_##IDX);               \
    PerfettoPbMsgAppendDoubleField(                                            \
        &perfetto_i_dbg_ann, PERFETTO_I_PROTOS_DEBUG_ANNOTATION_DOUBLE_VALUE,  \
        perfetto_i_dbg_arg_value_##IDX);                                       \
    PerfettoPbMsgEndNested(&perfetto_i_te_msg);                                \
  } while (0)

#define PERFETTO_I_TE_LL_ARG_STRING_OUTSIDE_FOR_DECL(NAME_AND_VALUE, IDX) \
  const char* perfetto_i_dbg_arg_name_##IDX =                             \
      PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE);                             \
  const char* perfetto_i_dbg_arg_value_##IDX =                            \
      PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE);                            \
  uint64_t perfetto_i_dbg_arg_iid_##IDX;
#define PERFETTO_I_TE_LL_ARG_STRING_TE_CODE(NAME_AND_VALUE, IDX)               \
  do {                                                                         \
    struct PerfettoPbMsg perfetto_i_dbg_ann;                                   \
    PerfettoPbMsgBeginNested(&perfetto_i_te_msg, &perfetto_i_dbg_ann,          \
                             PERFETTO_I_PROTOS_TRACK_EVENT_DEBUG_ANNOTATION);  \
    PerfettoPbMsgAppendType0Field(&perfetto_i_dbg_ann,                         \
                                  PERFETTO_I_PROTOS_DEBUG_ANNOTATION_NAME_IID, \
                                  perfetto_i_dbg_arg_iid_##IDX);               \
    PerfettoPbMsgAppendCStrField(                                              \
        &perfetto_i_dbg_ann, PERFETTO_I_PROTOS_DEBUG_ANNOTATION_STRING_VALUE,  \
        perfetto_i_dbg_arg_value_##IDX);                                       \
    PerfettoPbMsgEndNested(&perfetto_i_te_msg);                                \
  } while (0)

#define PERFETTO_I_TE_LL_ARG_POINTER_OUTSIDE_FOR_DECL(NAME_AND_VALUE, IDX) \
  const char* perfetto_i_dbg_arg_name_##IDX =                              \
      PERFETTO_I_TE_ARG_NAME(NAME_AND_VALUE);                              \
  void* perfetto_i_dbg_arg_value_##IDX =                                   \
      PERFETTO_I_TE_ARG_VALUE(NAME_AND_VALUE);                             \
  uint64_t perfetto_i_dbg_arg_iid_##IDX;
#define PERFETTO_I_TE_LL_ARG_POINTER_TE_CODE(NAME_AND_VALUE, IDX)              \
  do {                                                                         \
    struct PerfettoPbMsg perfetto_i_dbg_ann;                                   \
    PerfettoPbMsgBeginNested(&perfetto_i_te_msg, &perfetto_i_dbg_ann,          \
                             PERFETTO_I_PROTOS_TRACK_EVENT_DEBUG_ANNOTATION);  \
    PerfettoPbMsgAppendType0Field(&perfetto_i_dbg_ann,                         \
                                  PERFETTO_I_PROTOS_DEBUG_ANNOTATION_NAME_IID, \
                                  perfetto_i_dbg_arg_iid_##IDX);               \
    PerfettoPbMsgAppendType0Field(                                             \
        &perfetto_i_dbg_ann, PERFETTO_I_PROTOS_DEBUG_ANNOTATION_POINTER_VALUE, \
        PERFETTO_STATIC_CAST(uint64_t, perfetto_i_dbg_arg_value_##IDX));       \
    PerfettoPbMsgEndNested(&perfetto_i_te_msg);                                \
  } while (0)

// FLOW macros

#define PERFETTO_I_TE_LL_FLOW_OUTSIDE_FOR_DECL(FLOW, IDX) \
  struct PerfettoTeFlow perfetto_i_flow_##IDX = (FLOW);
#define PERFETTO_I_TE_LL_FLOW_TE_CODE(FLOW, IDX)                          \
  PerfettoPbMsgAppendFixed64Field(&perfetto_i_te_msg,                     \
                                  PERFETTO_I_PROTOS_TRACK_EVENT_FLOW_IDS, \
                                  perfetto_i_flow_##IDX.id)
#define PERFETTO_I_TE_LL_TERMINATING_FLOW_TE_CODE(FLOW, IDX)                  \
  PerfettoPbMsgAppendFixed64Field(                                            \
      &perfetto_i_te_msg, PERFETTO_I_PROTOS_TRACK_EVENT_TERMINATING_FLOW_IDS, \
      perfetto_i_flow_##IDX.id)

// CUSTOM_FUNC macros
#define PERFETTO_I_TE_CUSTOM_FUNC_CALL(MACRO, ARGS) MACRO ARGS
#define PERFETTO_I_TE_CUSTOM_FUNC_EXTRACT_FUNC(FUNC, ...) FUNC
#define PERFETTO_I_TE_CUSTOM_FUNC_EXTRACT_ARGS(FUNC, ...) __VA_ARGS__
#define PERFETTO_I_TE_CUSTOM_FUNC_FUNC(FUNC_AND_ARGS)                    \
  PERFETTO_I_TE_CUSTOM_FUNC_CALL(PERFETTO_I_TE_CUSTOM_FUNC_EXTRACT_FUNC, \
                                 FUNC_AND_ARGS)
#define PERFETTO_I_TE_CUSTOM_FUNC_ARGS(FUNC_AND_ARGS)                    \
  PERFETTO_I_TE_CUSTOM_FUNC_CALL(PERFETTO_I_TE_CUSTOM_FUNC_EXTRACT_ARGS, \
                                 FUNC_AND_ARGS)

#define PERFETTO_I_TE_LL_CUSTOM_FUNC_TE_CODE(FUNC_AND_ARGS, IDX)         \
  do {                                                                   \
    PERFETTO_I_TE_CUSTOM_FUNC_FUNC(FUNC_AND_ARGS)                        \
    (&perfetto_i_te_msg, PERFETTO_I_TE_CUSTOM_FUNC_ARGS(FUNC_AND_ARGS)); \
  } while (0)

#define PERFETTO_I_TE_LL_FLUSH_AFTER_PACKET_CODE(ARG, IDX) \
  PerfettoTeLlFlushPacket(&perfetto_i_te_ctx);

#define PERFETTO_I_TE_LL_OUTSIDE_FOR_DECL(REQ, P, A, B, C, D, E, F, G, H, IDX) \
  C(P, IDX)
#define PERFETTO_I_TE_LL_OUTSIDE_FOR_CODE(REQ, P, A, B, C, D, E, F, G, H, IDX) \
  D(P, IDX)
#define PERFETTO_I_TE_LL_INSIDE_FOR_CODE(REQ, P, A, B, C, D, E, F, G, H, IDX) \
  E(P, IDX)
#define PERFETTO_I_TE_LL_INTERN_CODE(REQ, P, A, B, C, D, E, F, G, H, IDX) \
  F(P, IDX)
#define PERFETTO_I_TE_LL_TE_CODE(REQ, P, A, B, C, D, E, F, G, H, IDX) G(P, IDX)
#define PERFETTO_I_TE_LL_AFTER_PACKET_CODE(REQ, P, A, B, C, D, E, F, G, H, \
                                           IDX)                            \
  H(P, IDX)

// The skeleton of the low level tracing macro.
#define PERFETTO_I_TE_LL_SKEL(REG_CAT, PARAM1, PARAM2, PARAM3, PARAM4)         \
  do {                                                                         \
    if (PERFETTO_UNLIKELY(                                                     \
            atomic_load_explicit((REG_CAT).enabled, memory_order_relaxed))) {  \
      struct PerfettoTeRegisteredCategory perfetto_i_reg_cat = (REG_CAT);      \
      bool perfetto_i_timestamp_set = false;                                   \
      struct PerfettoTeTimestamp perfetto_i_tts;                               \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_OUTSIDE_FOR_DECL, PARAM1, 1)       \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_OUTSIDE_FOR_DECL, PARAM2, 2)       \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_OUTSIDE_FOR_DECL, PARAM3, 3)       \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_OUTSIDE_FOR_DECL, PARAM4, 4)       \
                                                                               \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_OUTSIDE_FOR_CODE, PARAM1, 1);      \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_OUTSIDE_FOR_CODE, PARAM2, 2);      \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_OUTSIDE_FOR_CODE, PARAM3, 3);      \
      PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_OUTSIDE_FOR_CODE, PARAM4, 4);      \
      if (!perfetto_i_timestamp_set) {                                         \
        perfetto_i_tts = PerfettoTeGetTimestamp();                             \
      }                                                                        \
      for (struct PerfettoTeLlIterator perfetto_i_te_ctx =                     \
               PerfettoTeLlStartSlowPath(&perfetto_i_reg_cat,                  \
                                         &perfetto_i_tts);                     \
           perfetto_i_te_ctx.impl.ds.tracer != PERFETTO_NULLPTR;               \
           PerfettoTeLlNext(&perfetto_i_reg_cat, &perfetto_i_tts,              \
                            &perfetto_i_te_ctx)) {                             \
        PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_INSIDE_FOR_CODE, PARAM1, 1);     \
        PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_INSIDE_FOR_CODE, PARAM2, 2);     \
        PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_INSIDE_FOR_CODE, PARAM3, 3);     \
        PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_INSIDE_FOR_CODE, PARAM4, 4);     \
        {                                                                      \
          struct PerfettoPbMsgWriter perfetto_i_writer =                       \
              PerfettoTeLlNewPacket(&perfetto_i_te_ctx);                       \
          struct PerfettoPbMsg perfetto_i_trace_packet;                        \
          PerfettoPbMsgInit(&perfetto_i_trace_packet, &perfetto_i_writer);     \
                                                                               \
          PerfettoTeLlWriteTimestamp(                                          \
              &perfetto_i_trace_packet, &perfetto_i_tts,                       \
              perfetto_i_te_ctx.impl.tls, perfetto_i_te_ctx.impl.incr);        \
                                                                               \
          PerfettoPbMsgAppendType0Field(                                       \
              &perfetto_i_trace_packet,                                        \
              PERFETTO_I_PROTOS_TRACE_PACKET_SEQUENCE_FLAGS,                   \
              2 /*needs incremental state*/);                                  \
          {                                                                    \
            bool perfetto_i_te_interned_started = false;                       \
            struct PerfettoPbMsg perfetto_i_te_interned;                       \
            if (perfetto_i_type != PERFETTO_TE_TYPE_SLICE_END &&               \
                perfetto_i_type != PERFETTO_TE_TYPE_COUNTER) {                 \
              PerfettoTeLlInternRegisteredCat(                                 \
                  perfetto_i_te_ctx.impl.incr, &perfetto_i_trace_packet,       \
                  &perfetto_i_te_interned, &perfetto_i_te_interned_started,    \
                  &perfetto_i_reg_cat);                                        \
            }                                                                  \
            PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_INTERN_CODE, PARAM1, 1);     \
            PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_INTERN_CODE, PARAM2, 2);     \
            PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_INTERN_CODE, PARAM3, 3);     \
            PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_INTERN_CODE, PARAM4, 4);     \
            if (perfetto_i_te_interned_started) {                              \
              PerfettoPbMsgEndNested(&perfetto_i_trace_packet);                \
            }                                                                  \
          }                                                                    \
          {                                                                    \
            struct PerfettoPbMsg perfetto_i_te_msg;                            \
            PerfettoPbMsgBeginNested(                                          \
                &perfetto_i_trace_packet, &perfetto_i_te_msg,                  \
                PERFETTO_I_PROTOS_TRACE_PACKET_TRACK_EVENT);                   \
            PerfettoPbMsgAppendType0Field(                                     \
                &perfetto_i_te_msg, PERFETTO_I_PROTOS_TRACK_EVENT_TYPE,        \
                PERFETTO_STATIC_CAST(uint64_t, perfetto_i_type));              \
                                                                               \
            if (perfetto_i_type != PERFETTO_TE_TYPE_SLICE_END &&               \
                perfetto_i_type != PERFETTO_TE_TYPE_COUNTER) {                 \
              PerfettoTeLlWriteRegisteredCat(&perfetto_i_te_msg,               \
                                             &perfetto_i_reg_cat);             \
            }                                                                  \
                                                                               \
            PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_TE_CODE, PARAM1, 1);         \
            PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_TE_CODE, PARAM2, 2);         \
            PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_TE_CODE, PARAM3, 3);         \
            PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_TE_CODE, PARAM4, 4);         \
                                                                               \
            PerfettoPbMsgEndNested(&perfetto_i_trace_packet);                  \
          }                                                                    \
                                                                               \
          PerfettoTeLlFinishPacket(&perfetto_i_te_ctx,                         \
                                   &perfetto_i_trace_packet);                  \
          PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_AFTER_PACKET_CODE, PARAM1, 1); \
          PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_AFTER_PACKET_CODE, PARAM2, 2); \
          PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_AFTER_PACKET_CODE, PARAM3, 3); \
          PERFETTO_I_TE_EXPAND(PERFETTO_I_TE_LL_AFTER_PACKET_CODE, PARAM4, 4); \
        }                                                                      \
      }                                                                        \
    }                                                                          \
  } while (0)

// This shows up in the compiler error stack if the PERFETTO_TE macro is called
// with too many params.
#define PERFETTO_I_TE_IMPL_TOO_MANY_PARAMS(ZERO)

#define PERFETTO_I_TE_IMPL_CHECK_TOO_MANY_PARAMS(_1, _2, _3, _4, X, ...) \
  PERFETTO_I_TE_IMPL_TOO_MANY_PARAMS X

#define PERFETTO_I_TE_IMPL_CHECK_LESS_THAN_4_PARAMS(...) \
  PERFETTO_I_TE_IMPL_CHECK_TOO_MANY_PARAMS(__VA_ARGS__, (0), (0), (0), (0))

// The following macros detect if any of the PERFETTO_TE requires the low level
// implementation instead of the high level one. PERFETTO_I_TE_LL_REQ expands to
// two params, PERFETTO_I_TE_HL_REQ expands to only one. All the REQs from the
// params are concatenated: based on the total number of params, we can detect
// if any on them was PERFETTO_I_TE_LL_REQ.
#define PERFETTO_I_TE_IMPL_REQ__(...) __VA_ARGS__
#define PERFETTO_I_TE_IMPL_REQ_(REQ, ...) PERFETTO_I_TE_IMPL_REQ__ REQ
#define PERFETTO_I_TE_IMPL_REQ(PARAMS) PERFETTO_I_TE_IMPL_REQ_ PARAMS
#define LIST_REQUIREMENTS(PARAM1, PARAM2, PARAM3, PARAM4)          \
  (PERFETTO_I_TE_IMPL_REQ(PARAM1), PERFETTO_I_TE_IMPL_REQ(PARAM2), \
   PERFETTO_I_TE_IMPL_REQ(PARAM3), PERFETTO_I_TE_IMPL_REQ(PARAM4))
#define PERFETTO_I_TE_IMPL_SELECT_MACRO_NINTH(_1, _2, _3, _4, _5, _6, _7, _8, \
                                              X, ...)                         \
  X
#define PERFETTO_I_TE_IMPL_SELECT_MACRO_EXPAND_4_PARAMS_(A) \
  PERFETTO_I_TE_IMPL_SELECT_MACRO_NINTH A
#define PERFETTO_I_TE_IMPL_SELECT_MACRO_EXPAND_4_PARAMS(...)      \
  PERFETTO_I_TE_IMPL_SELECT_MACRO_EXPAND_4_PARAMS_(               \
      (__VA_ARGS__, PERFETTO_I_TE_LL_SKEL, PERFETTO_I_TE_LL_SKEL, \
       PERFETTO_I_TE_LL_SKEL, PERFETTO_I_TE_LL_SKEL, PERFETTO_I_TE_HL_SKEL))
#define PERFETTO_I_TE_IMPL_SELECT_MACRO_EXPAND(A) \
  PERFETTO_I_TE_IMPL_SELECT_MACRO_EXPAND_4_PARAMS A

// Selects a skeleton macro based on the params
#define PERFETTO_I_TE_IMPL_SELECT_MACRO(...) \
  PERFETTO_I_TE_IMPL_SELECT_MACRO_EXPAND(LIST_REQUIREMENTS(__VA_ARGS__))

// Specifies that a param requires the low level macro implementation.
#define PERFETTO_I_TE_LL_REQ (0, 0)
// Specifies that a param is fine with the high level macro implementation.
#define PERFETTO_I_TE_HL_REQ (0)

#define PERFETTO_I_TE_IMPL_CALL3(MACRO, ARGUMENTS) MACRO ARGUMENTS

#define PERFETTO_I_TE_IMPL_4_PARAMS(CAT, PARAM1, PARAM2, PARAM3, PARAM4) \
  PERFETTO_I_TE_IMPL_CALL3(                                              \
      PERFETTO_I_TE_IMPL_SELECT_MACRO(PARAM1, PARAM2, PARAM3, PARAM4),   \
      (CAT, PARAM1, PARAM2, PARAM3, PARAM4))

#define PERFETTO_I_TE_IMPL_CALL2(MACRO, ARGUMENTS) MACRO ARGUMENTS

#define PERFETTO_I_TE_IMPL_IGNORE_MORE_THAN_4(CAT, PARAM1, PARAM2, PARAM3, \
                                              PARAM4, ...)                 \
  PERFETTO_I_TE_IMPL_CALL2(PERFETTO_I_TE_IMPL_4_PARAMS,                    \
                           (CAT, PARAM1, PARAM2, PARAM3, PARAM4))

#define PERFETTO_I_TE_IMPL_CALL(MACRO, ARGUMENTS) MACRO ARGUMENTS

// Instead of a previously registered category, this macro can be used to
// specify that the category will be provided dynamically as a param.
#define PERFETTO_TE_DYNAMIC_CATEGORY PerfettoTeRegisteredDynamicCategory()

// -----------------------------------------
// Possible params for the PERFETTO_TE macro
// -----------------------------------------

#define PERFETTO_TE_NO_PARAM()                                             \
  (PERFETTO_I_TE_HL_REQ, PERFETTO_I_NOP(), PERFETTO_I_NOP, PERFETTO_I_NOP, \
   PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_NOP,         \
   PERFETTO_I_NOP, PERFETTO_I_NOP)

#define PERFETTO_TE_INT_COUNTER(C)                                       \
  (PERFETTO_I_TE_HL_REQ, C, PERFETTO_I_TE_HL_COUNTER_DECLARE,            \
   PERFETTO_I_TE_HL_INT_COUNTER_EXTRA,                                   \
   PERFETTO_I_TE_LL_INT_COUNTER_OUTSIDE_FOR_DECL, PERFETTO_I_NOP,        \
   PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_TE_LL_INT_COUNTER_TE_CODE, \
   PERFETTO_I_NOP)

#define PERFETTO_TE_DOUBLE_COUNTER(C)                                       \
  (PERFETTO_I_TE_HL_REQ, C, PERFETTO_I_TE_HL_COUNTER_DECLARE,               \
   PERFETTO_I_TE_HL_DOUBLE_COUNTER_EXTRA,                                   \
   PERFETTO_I_TE_LL_DOUBLE_COUNTER_OUTSIDE_FOR_DECL, PERFETTO_I_NOP,        \
   PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_TE_LL_DOUBLE_COUNTER_TE_CODE, \
   PERFETTO_I_NOP)

#define PERFETTO_TE_SLICE_BEGIN(NAME)                                \
  (PERFETTO_I_TE_HL_REQ, NAME, PERFETTO_I_TE_HL_SLICE_BEGIN_DECLARE, \
   PERFETTO_I_TE_HL_SLICE_BEGIN_EXTRA,                               \
   PERFETTO_I_TE_LL_SLICE_BEGIN_OUTSIDE_FOR_DECL, PERFETTO_I_NOP,    \
   PERFETTO_I_NOP, PERFETTO_I_TE_LL_SLICE_BEGIN_INTERN_CODE,         \
   PERFETTO_I_TE_LL_SLICE_BEGIN_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_SLICE_END()                                                \
  (PERFETTO_I_TE_HL_REQ, PERFETTO_I_NOP(), PERFETTO_I_TE_HL_SLICE_END_DECLARE, \
   PERFETTO_I_NOP, PERFETTO_I_TE_LL_SLICE_END_OUTSIDE_FOR_DECL,                \
   PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_NOP,             \
   PERFETTO_I_NOP)

#define PERFETTO_TE_INSTANT(NAME)                                             \
  (PERFETTO_I_TE_HL_REQ, NAME, PERFETTO_I_TE_HL_INSTANT_DECLARE,              \
   PERFETTO_I_TE_HL_INSTANT_EXTRA, PERFETTO_I_TE_LL_INSTANT_OUTSIDE_FOR_DECL, \
   PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_TE_LL_INSTANT_INTERN_CODE,      \
   PERFETTO_I_TE_LL_INSTANT_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_TIMESTAMP(T)                                \
  (PERFETTO_I_TE_HL_REQ, T, PERFETTO_I_TE_HL_TIMESTAMP_DECLARE, \
   PERFETTO_I_TE_HL_TIMESTAMP_EXTRA, PERFETTO_I_NOP,            \
   PERFETTO_I_TE_LL_TIMESTAMP_OUTSIDE_FOR_CODE, PERFETTO_I_NOP, \
   PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_NOP)

#define PERFETTO_TE_REGISTERED_TRACK(T)                                \
  (PERFETTO_I_TE_HL_REQ, T, PERFETTO_I_TE_HL_REGISTERED_TRACK_DECLARE, \
   PERFETTO_I_TE_HL_REGISTERED_TRACK_EXTRA,                            \
   PERFETTO_I_TE_LL_REGISTERED_TRACK_OUTSIDE_FOR_DECL, PERFETTO_I_NOP, \
   PERFETTO_I_TE_LL_REGISTERED_TRACK_INSIDE_FOR_CODE, PERFETTO_I_NOP,  \
   PERFETTO_I_TE_LL_REGISTERED_TRACK_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_DYNAMIC_CATEGORY_STRING(S)                                \
  (PERFETTO_I_TE_HL_REQ, S, PERFETTO_I_TE_HL_DYNAMIC_CATEGORY_STRING_DECLARE, \
   PERFETTO_I_TE_HL_DYNAMIC_CATEGORY_STRING_EXTRA,                            \
   PERFETTO_I_TE_LL_DYN_CAT_STRING_OUTSIDE_FOR_DECL, PERFETTO_I_NOP,          \
   PERFETTO_I_TE_LL_DYN_CAT_STRING_INSIDE_FOR_CODE, PERFETTO_I_NOP,           \
   PERFETTO_I_TE_LL_DYN_CAT_STRING_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_ARG_BOOL(NAME, VALUE)                                      \
  (PERFETTO_I_TE_HL_REQ, (NAME, VALUE), PERFETTO_I_TE_HL_ARG_DECLARE,          \
   PERFETTO_I_TE_HL_ARG_BOOL_EXTRA,                                            \
   PERFETTO_I_TE_LL_ARG_BOOL_OUTSIDE_FOR_DECL, PERFETTO_I_NOP, PERFETTO_I_NOP, \
   PERFETTO_I_TE_LL_ARG_INTERN, PERFETTO_I_TE_LL_ARG_BOOL_TE_CODE,             \
   PERFETTO_I_NOP)

#define PERFETTO_TE_ARG_UINT64(NAME, VALUE)                           \
  (PERFETTO_I_TE_HL_REQ, (NAME, VALUE), PERFETTO_I_TE_HL_ARG_DECLARE, \
   PERFETTO_I_TE_HL_ARG_UINT64_EXTRA,                                 \
   PERFETTO_I_TE_LL_ARG_UINT64_OUTSIDE_FOR_DECL, PERFETTO_I_NOP,      \
   PERFETTO_I_NOP, PERFETTO_I_TE_LL_ARG_INTERN,                       \
   PERFETTO_I_TE_LL_ARG_UINT64_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_ARG_INT64(NAME, VALUE)                            \
  (PERFETTO_I_TE_HL_REQ, (NAME, VALUE), PERFETTO_I_TE_HL_ARG_DECLARE, \
   PERFETTO_I_TE_HL_ARG_INT64_EXTRA,                                  \
   PERFETTO_I_TE_LL_ARG_INT64_OUTSIDE_FOR_DECL, PERFETTO_I_NOP,       \
   PERFETTO_I_NOP, PERFETTO_I_TE_LL_ARG_INTERN,                       \
   PERFETTO_I_TE_LL_ARG_INT64_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_ARG_DOUBLE(NAME, VALUE)                           \
  (PERFETTO_I_TE_HL_REQ, (NAME, VALUE), PERFETTO_I_TE_HL_ARG_DECLARE, \
   PERFETTO_I_TE_HL_ARG_DOUBLE_EXTRA,                                 \
   PERFETTO_I_TE_LL_ARG_DOUBLE_OUTSIDE_FOR_DECL, PERFETTO_I_NOP,      \
   PERFETTO_I_NOP, PERFETTO_I_TE_LL_ARG_INTERN,                       \
   PERFETTO_I_TE_LL_ARG_DOUBLE_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_ARG_STRING(NAME, VALUE)                           \
  (PERFETTO_I_TE_HL_REQ, (NAME, VALUE), PERFETTO_I_TE_HL_ARG_DECLARE, \
   PERFETTO_I_TE_ARG_HL_STRING_EXTRA,                                 \
   PERFETTO_I_TE_LL_ARG_STRING_OUTSIDE_FOR_DECL, PERFETTO_I_NOP,      \
   PERFETTO_I_NOP, PERFETTO_I_TE_LL_ARG_INTERN,                       \
   PERFETTO_I_TE_LL_ARG_STRING_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_ARG_POINTER(NAME, VALUE)                          \
  (PERFETTO_I_TE_HL_REQ, (NAME, VALUE), PERFETTO_I_TE_HL_ARG_DECLARE, \
   PERFETTO_I_TE_HL_ARG_POINTER_EXTRA,                                \
   PERFETTO_I_TE_LL_ARG_POINTER_OUTSIDE_FOR_DECL, PERFETTO_I_NOP,     \
   PERFETTO_I_NOP, PERFETTO_I_TE_LL_ARG_INTERN,                       \
   PERFETTO_I_TE_LL_ARG_POINTER_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_FLOW(VALUE)                                         \
  (PERFETTO_I_TE_HL_REQ, VALUE, PERFETTO_I_TE_HL_FLOW_DECLARE,          \
   PERFETTO_I_TE_HL_FLOW_EXTRA, PERFETTO_I_TE_LL_FLOW_OUTSIDE_FOR_DECL, \
   PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_NOP,                      \
   PERFETTO_I_TE_LL_FLOW_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_TERMINATING_FLOW(VALUE)                                \
  (PERFETTO_I_TE_HL_REQ, VALUE, PERFETTO_I_TE_HL_FLOW_DECLARE,             \
   PERFETTO_I_TE_HL_TERMINATING_FLOW_EXTRA,                                \
   PERFETTO_I_TE_LL_FLOW_OUTSIDE_FOR_DECL, PERFETTO_I_NOP, PERFETTO_I_NOP, \
   PERFETTO_I_NOP, PERFETTO_I_TE_LL_TERMINATING_FLOW_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_NAMED_TRACK(NAME, ID, PARENT_UUID)            \
  (PERFETTO_I_TE_LL_REQ, (NAME, ID, PARENT_UUID), PERFETTO_I_NOP, \
   PERFETTO_I_NOP, PERFETTO_I_TE_LL_NAMED_TRACK_OUTSIDE_FOR_DECL, \
   PERFETTO_I_NOP, PERFETTO_I_TE_LL_NAMED_TRACK_INSIDE_FOR_CODE,  \
   PERFETTO_I_NOP, PERFETTO_I_TE_LL_NAMED_TRACK_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_CUSTOM_FUNC(FUNC, ...)                                    \
  (PERFETTO_I_TE_LL_REQ, (FUNC, __VA_ARGS__), PERFETTO_I_NOP, PERFETTO_I_NOP, \
   PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_NOP,            \
   PERFETTO_I_TE_LL_CUSTOM_FUNC_TE_CODE, PERFETTO_I_NOP)

#define PERFETTO_TE_FLUSH()                                                \
  (PERFETTO_I_TE_HL_REQ, PERFETTO_I_NOP(), PERFETTO_I_TE_HL_FLUSH_DECLARE, \
   PERFETTO_I_TE_HL_FLUSH_EXTRA, PERFETTO_I_NOP, PERFETTO_I_NOP,           \
   PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_NOP,                         \
   PERFETTO_I_TE_LL_FLUSH_AFTER_PACKET_CODE)

#define PERFETTO_TE_FORCE_LL()                                             \
  (PERFETTO_I_TE_LL_REQ, PERFETTO_I_NOP(), PERFETTO_I_NOP, PERFETTO_I_NOP, \
   PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_NOP, PERFETTO_I_NOP,         \
   PERFETTO_I_NOP, PERFETTO_I_NOP)

// ----------------------------------
// The main PERFETTO_TE tracing macro
// ----------------------------------

// If tracing is active and the passed tracing category is enabled, adds an
// entry in the tracing stream of the perfetto track event data source.
// Parameters:
// * `CAT`: The tracing category (it should be a struct
//   PerfettoTeRegisteredCategory object). It can be
//   PERFETTO_TE_DYNAMIC_CATEGORY for dynamic categories.
// * `...`: One or more (up to 4) macro parameters from the above list that
//   specify the data to be traced.
//
// Examples:
//
// PERFETTO_TE(category, PERFETTO_TE_SLICE_BEGIN("name"),
//             PERFETTO_TE_ARG_UINT64("extra_arg", 42));
// PERFETTO_TE(category, PERFETTO_TE_SLICE_END());
//
#define PERFETTO_TE(CAT, ...)                                            \
  PERFETTO_I_TE_IMPL_CHECK_LESS_THAN_4_PARAMS(__VA_ARGS__)               \
  PERFETTO_I_TE_IMPL_CALL(                                               \
      PERFETTO_I_TE_IMPL_IGNORE_MORE_THAN_4,                             \
      (CAT, __VA_ARGS__, PERFETTO_TE_NO_PARAM(), PERFETTO_TE_NO_PARAM(), \
       PERFETTO_TE_NO_PARAM(), PERFETTO_TE_NO_PARAM()))

#endif  // INCLUDE_PERFETTO_PUBLIC_TE_MACROS_H_
