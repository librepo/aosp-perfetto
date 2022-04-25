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

#ifndef INCLUDE_PERFETTO_PUBLIC_DATA_SOURCE_H_
#define INCLUDE_PERFETTO_PUBLIC_DATA_SOURCE_H_

#include <malloc.h>
#include <string.h>
#include <threads.h>

#include "perfetto/public/abi/atomic.h"
#include "perfetto/public/abi/data_source_abi.h"
#include "perfetto/public/compiler.h"
#include "perfetto/public/pb_msg.h"
#include "perfetto/public/pb_utils.h"

#ifdef __cplusplus
extern "C" {
#endif

// A data source type.
struct PerfettoDsType {
  // (Atomic) pointer to a (atomic) boolean, which is set to true if there is at
  // least one enabled instance of this data source type.
  PERFETTO_ATOMIC(PERFETTO_ATOMIC(bool) *) enabled;
  struct PerfettoDsTypeImpl* impl;
};

// The thread local state required for each data source type.
struct PerfettoDsTypeTls {
  struct PerfettoDsTypeTlsImpl* impl;
};

// Declares a global data source type called `NAME`.
#define PERFETTO_DS_TYPE_DECLARE(NAME) \
  extern struct PerfettoDsType NAME;   \
  extern thread_local struct PerfettoDsTypeTls NAME##_tls_state

// Defines a global data source type called `NAME`.
#define PERFETTO_DS_TYPE(NAME)                                           \
  PERFETTO_DS_TYPE_DECLARE(NAME);                                        \
  struct PerfettoDsType NAME = {ATOMIC_VAR_INIT(&perfetto_atomic_false), \
                                PERFETTO_NULLPTR};                       \
  thread_local struct PerfettoDsTypeTls NAME##_tls_state

static inline struct PerfettoDsTypeImplCallbacks PerfettoDsTypeNoCallbacks(
    void) {
  struct PerfettoDsTypeImplCallbacks ret = {
      PERFETTO_NULLPTR, PERFETTO_NULLPTR, PERFETTO_NULLPTR, PERFETTO_NULLPTR,
      PERFETTO_NULLPTR, PERFETTO_NULLPTR, PERFETTO_NULLPTR, PERFETTO_NULLPTR};
  return ret;
}

// Registers the data source type `ds_type`, named `data_source_name` with the
// global perfetto producer.
//
// `callbacks` are called when certain events happen on the data source type.
// PerfettoDsTypeNoCallbacks() can be used if callbacks are not needed.
//
// TODO(ddiproietto): Accept the full DataSourceDescriptor, not just the
// data_source_name
static inline bool PerfettoDsTypeRegister(
    struct PerfettoDsType* ds_type,
    const char* data_source_name,
    struct PerfettoDsTypeImplCallbacks callbacks) {
  // Build the DataSourceDescriptor protobuf message.
  size_t data_source_name_len = strlen(data_source_name);
  uint8_t* data_source_desc = PERFETTO_STATIC_CAST(
      uint8_t*, malloc(data_source_name_len + PERFETTO_PB_VARINT_MAX_SIZE_32 +
                       PERFETTO_PB_VARINT_MAX_SIZE_64));
  uint8_t* write_ptr = data_source_desc;
  const int32_t name_field_id = 1;  // perfetto.protos.DataSourceDescriptor.name
  write_ptr = PerfettoPbWriteVarInt(
      PerfettoPbMakeTag(name_field_id, PERFETTO_PB_WIRE_TYPE_DELIMITED),
      write_ptr);
  write_ptr = PerfettoPbWriteVarInt(data_source_name_len, write_ptr);
  memcpy(write_ptr, data_source_name, data_source_name_len);
  write_ptr += data_source_name_len;

  struct PerfettoDsTypeImpl* ds_type_impl = PerfettoDsTypeImplCreate(
      &ds_type->enabled, callbacks, data_source_desc,
      PERFETTO_STATIC_CAST(size_t, write_ptr - data_source_desc));
  free(data_source_desc);
  if (!ds_type_impl) {
    return false;
  }
  ds_type->impl = ds_type_impl;
  return true;
}

// Iterator for all the active instances (on this thread) of a data source type.
struct PerfettoDsTypeTracerIterator {
  struct PerfettoDsTypeImplTracerIterator impl;
};

static inline struct PerfettoDsTypeTracerIterator
PerfettoDsTypeTraceIterateStart(struct PerfettoDsType* ds_type,
                                struct PerfettoDsTypeTls* ds_type_tls) {
  struct PerfettoDsTypeTracerIterator ret;
  PERFETTO_ATOMIC(bool)* enabled =
      atomic_load_explicit(&ds_type->enabled, memory_order_relaxed);
  if (PERFETTO_LIKELY(!atomic_load_explicit(enabled, memory_order_relaxed))) {
    // Tracing fast path: bail out immediately if the enabled flag is false.
    ret.impl.tracer = PERFETTO_NULLPTR;
  } else {
    // Else, make an ABI call to start iteration over the data source type
    // active instances.
    ret.impl =
        PerfettoDsTypeImplTraceIterateStart(ds_type->impl, &ds_type_tls->impl);
  }
  return ret;
}

static inline void PerfettoDsTypeTraceIterateNext(
    struct PerfettoDsType* ds_type,
    struct PerfettoDsTypeTls* ds_type_tls,
    struct PerfettoDsTypeTracerIterator* iterator) {
  PerfettoDsTypeImplTraceIterateNext(ds_type->impl, ds_type_tls->impl,
                                     &iterator->impl);
}

static inline void PerfettoDsTypeTraceIterateBreak(
    struct PerfettoDsType* ds_type,
    struct PerfettoDsTypeTls* ds_type_tls,
    struct PerfettoDsTypeTracerIterator* iterator) {
  if (iterator->impl.tracer) {
    PerfettoDsTypeImplTraceIterateBreak(ds_type->impl, ds_type_tls->impl);
  }
}

// For loop over the active instances of a data source type.
//
// `NAME` is the data source type, defined with PERFETTO_DS_TYPE.
//
// A local variable called `ITERATOR` will be instantiated. It can be used to
// perform tracing on each instance.
//
// N.B. The iteration MUST NOT be interrupted early with `break`.
// PERFETTO_DS_TYPE_TRACE_BREAK should be used instead.
#define PERFETTO_DS_TYPE_TRACE(NAME, ITERATOR)                          \
  for (struct PerfettoDsTypeTracerIterator ITERATOR =                   \
           PerfettoDsTypeTraceIterateStart(&(NAME), &NAME##_tls_state); \
       (ITERATOR).impl.tracer != NULL; PerfettoDsTypeTraceIterateNext(  \
           &(NAME), &NAME##_tls_state, &(ITERATOR)))

// Used to break the iteration in a PERFETTO_DS_TYPE_TRACE loop.
#define PERFETTO_DS_TYPE_TRACE_BREAK(NAME, ITERATOR)                        \
  PerfettoDsTypeTraceIterateBreak(&(NAME), &NAME##_tls_state, &(ITERATOR)); \
  break

static inline void* PerfettoDsTypeGetCustomTls(
    struct PerfettoDsType* ds_type,
    struct PerfettoDsTypeTracerIterator* iterator) {
  return PerfettoDsTypeImplGetCustomTls(ds_type->impl, iterator->impl.tracer,
                                        iterator->impl.inst_id);
}

static inline void* PerfettoDsTypeGetIncrementalState(
    struct PerfettoDsType* ds_type,
    struct PerfettoDsTypeTracerIterator* iterator) {
  return PerfettoDsTypeImplGetIncrementalState(
      ds_type->impl, iterator->impl.tracer, iterator->impl.inst_id);
}

static inline struct PerfettoPbMsgWriter PerfettoDsTypeTracerNewPacket(
    struct PerfettoDsTypeTracerIterator* iterator) {
  struct PerfettoPbMsgWriter ret;
  ret.writer = PerfettoDsTracerImplNewPacket(iterator->impl.tracer);
  return ret;
}

static inline void PerfettoDsTypeTracerFinishPacket(
    struct PerfettoDsTypeTracerIterator* iterator,
    struct PerfettoPbMsg* msg) {
  PerfettoPbMsgFinalize(msg);
  PerfettoDsTracerImplFinishPacket(iterator->impl.tracer, &msg->writer->writer);
}

static inline void PerfettoDsTypeTracerFlush(
    struct PerfettoDsTypeTracerIterator* iterator,
    PerfettoDsTracerOnFlushCb cb,
    void* ctx) {
  PerfettoDsTracerImplFlush(iterator->impl.tracer, cb, ctx);
}

#ifdef __cplusplus
}
#endif

#endif  // INCLUDE_PERFETTO_PUBLIC_DATA_SOURCE_H_
