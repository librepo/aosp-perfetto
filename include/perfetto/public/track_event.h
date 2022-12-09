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

#ifndef INCLUDE_PERFETTO_PUBLIC_TRACK_EVENT_H_
#define INCLUDE_PERFETTO_PUBLIC_TRACK_EVENT_H_

#include <stdint.h>
#include <stdlib.h>

#include "perfetto/public/abi/heap_buffer.h"
#include "perfetto/public/abi/thread_utils_abi.h"
#include "perfetto/public/abi/track_event_abi.h"     // IWYU pragma: export
#include "perfetto/public/abi/track_event_hl_abi.h"  // IWYU pragma: export
#include "perfetto/public/abi/track_event_ll_abi.h"  // IWYU pragma: export
#include "perfetto/public/compiler.h"
#include "perfetto/public/fnv1a.h"
#include "perfetto/public/pb_msg.h"
#include "perfetto/public/tracing_pb_internal.h"  // IWYU pragma: export

// A registered category.
struct PerfettoTeRegisteredCategory {
  PERFETTO_ATOMIC(bool) * enabled;
  struct PerfettoTeRegisteredCategoryImpl* impl;
  struct PerfettoTeCategoryGroup group;
  uint64_t* cat_iids;
};

// Registers the category `reg_cat`. `reg_cat->group` must be filled before
// calling this. The rest of the structure is filled by the function.
static inline void PerfettoTeRegisteredCategoryRegister(
    struct PerfettoTeRegisteredCategory* reg_cat) {
  reg_cat->impl = PerfettoTeRegisteredCategoryImplCreate(&reg_cat->group);
  reg_cat->enabled = PerfettoTeRegisteredCategoryImplGetEnabled(reg_cat->impl);
  reg_cat->cat_iids = PERFETTO_STATIC_CAST(
      uint64_t*, calloc(sizeof(uint64_t), reg_cat->group.n_cats));
  PerfettoTeRegisteredCategoryGetIids(reg_cat->impl, reg_cat->cat_iids);
}

// Calls PerfettoTeRegisteredCategoryRegister() on multiple categories.
static inline void PerfettoTeRegisterCategories(
    struct PerfettoTeRegisteredCategory* reg_cats[],
    size_t size) {
  for (size_t i = 0; i < size; i++) {
    PerfettoTeRegisteredCategoryRegister(reg_cats[i]);
  }
}

// Registers `cb` to be called every time a data source instance with `reg_cat`
// enabled is created or destroyed. `user_arg` will be passed unaltered to `cb`.
//
// Returns true if the registration was successful, false otherwise (e.g.
// because `cb` with `user_arg` was already registered for `cat`).
static inline bool PerfettoTeRegisteredCategoryRegisterCb(
    struct PerfettoTeRegisteredCategory* reg_cat,
    PerfettoTeRegisteredCategoryImplCb cb,
    void* user_arg) {
  return PerfettoTeRegisteredCategoryImplRegisterCb(reg_cat->impl, cb,
                                                    user_arg);
}

// Unregisters the previously registered `cb`. `reg_cat`, `cb` and `user_arg`
// are used as a unique key.
//
// Returns true if the registered callback was found (and unregistered), false
// otherwise.
static inline bool PerfettoTeRegisteredCategoryUnregisterCb(
    struct PerfettoTeRegisteredCategory* reg_cat,
    PerfettoTeRegisteredCategoryImplCb cb,
    void* user_arg) {
  return PerfettoTeRegisteredCategoryImplUnregisterCb(reg_cat->impl, cb,
                                                      user_arg);
}

// Unregisters the category `reg_cat`. The category cannot be used for tracing
// anymore after this.
static inline void PerfettoTeRegisteredCategoryUnregister(
    struct PerfettoTeRegisteredCategory* reg_cat) {
  reg_cat->impl = PERFETTO_NULLPTR;
  reg_cat->enabled = &perfetto_atomic_false;
  free(reg_cat->cat_iids);
  reg_cat->cat_iids = PERFETTO_NULLPTR;
}

struct PerfettoTeRegisteredTrack {
  struct PerfettoTeRegisteredTrackImpl impl;
};

static inline uint64_t PerfettoTeProcessTrackUuid(void) {
  return perfetto_te_process_track_uuid;
}

static inline uint64_t PerfettoTeThreadTrackUuid(void) {
  return perfetto_te_process_track_uuid ^
         PERFETTO_STATIC_CAST(uint64_t, PerfettoGetThreadId());
}

static inline uint64_t PerfettoTeGlobalTrackUuid(void) {
  return 0;
}

static inline uint64_t PerfettoTeCounterTrackUuid(const char* name,
                                                  uint64_t parent_uuid) {
  const uint64_t kCounterMagic = 0xb1a4a67d7970839eul;
  uint64_t uuid = kCounterMagic;
  uuid ^= parent_uuid;
  uuid ^= PerfettoFnv1a(name, strlen(name));
  return uuid;
}

static inline uint64_t PerfettoTeNamedTrackUuid(const char* name,
                                                uint64_t id,
                                                uint64_t parent_uuid) {
  uint64_t uuid = parent_uuid;
  uuid ^= PerfettoFnv1a(name, strlen(name));
  uuid ^= id;
  return uuid;
}

static inline void PerfettoTeCounterTrackFillDesc(struct PerfettoPbMsg* desc,
                                                  const char* name,
                                                  uint64_t parent_track_uuid,
                                                  uint64_t track_uuid) {
  PerfettoPbMsgAppendType0Field(desc, PERFETTO_I_PROTOS_TRACK_DESCRIPTOR_UUID,
                                track_uuid);

  if (parent_track_uuid) {
    PerfettoPbMsgAppendType0Field(
        desc, PERFETTO_I_PROTOS_TRACK_DESCRIPTOR_PARENT_UUID,
        parent_track_uuid);
  }

  PerfettoPbMsgAppendCStrField(desc, PERFETTO_I_PROTOS_TRACK_DESCRIPTOR_NAME,
                               name);
  {
    struct PerfettoPbMsg cd;
    PerfettoPbMsgBeginNested(desc, &cd,
                             PERFETTO_I_PROTOS_TRACK_DESCRIPTOR_COUNTER);

    PerfettoPbMsgEndNested(desc);
  }
}

static inline void PerfettoTeNamedTrackFillDesc(struct PerfettoPbMsg* desc,
                                                const char* track_name,
                                                uint64_t id,
                                                uint64_t parent_track_uuid,
                                                uint64_t track_uuid) {
  (void)id;
  PerfettoPbMsgAppendType0Field(desc, PERFETTO_I_PROTOS_TRACK_DESCRIPTOR_UUID,
                                track_uuid);

  if (parent_track_uuid) {
    PerfettoPbMsgAppendType0Field(
        desc, PERFETTO_I_PROTOS_TRACK_DESCRIPTOR_PARENT_UUID,
        parent_track_uuid);
  }

  PerfettoPbMsgAppendCStrField(desc, PERFETTO_I_PROTOS_TRACK_DESCRIPTOR_NAME,
                               track_name);
}

static inline void PerfettoTeNamedTrackRegister(
    struct PerfettoTeRegisteredTrack* track,
    const char* name,
    uint64_t id,
    uint64_t parent_track_uuid) {
  uint64_t uuid;
  // Build the TrackDescriptor protobuf message.
  struct PerfettoPbMsgWriter writer;
  struct PerfettoHeapBuffer* hb = PerfettoHeapBufferCreate(&writer.writer);
  struct PerfettoPbMsg desc;
  PerfettoPbMsgInit(&desc, &writer);

  uuid = PerfettoTeNamedTrackUuid(name, id, parent_track_uuid);

  PerfettoTeNamedTrackFillDesc(&desc, name, id, parent_track_uuid, uuid);

  track->impl.descriptor_size = PerfettoStreamWriterWritten(&writer.writer);
  track->impl.descriptor = malloc(track->impl.descriptor_size);
  track->impl.uuid = uuid;
  PerfettoHeapBufferCopyContent(hb, &writer.writer, track->impl.descriptor,
                                track->impl.descriptor_size);
  PerfettoHeapBufferDestroy(hb, &writer.writer);
}

static inline void PerfettoTeCounterTrackRegister(
    struct PerfettoTeRegisteredTrack* track,
    const char* name,
    uint64_t parent_track_uuid) {
  uint64_t uuid;
  // Build the TrackDescriptor protobuf message.
  struct PerfettoPbMsgWriter writer;
  struct PerfettoHeapBuffer* hb = PerfettoHeapBufferCreate(&writer.writer);
  struct PerfettoPbMsg desc;
  PerfettoPbMsgInit(&desc, &writer);

  uuid = PerfettoTeCounterTrackUuid(name, parent_track_uuid);

  PerfettoTeCounterTrackFillDesc(&desc, name, parent_track_uuid, uuid);

  track->impl.descriptor_size = PerfettoStreamWriterWritten(&writer.writer);
  track->impl.descriptor = malloc(track->impl.descriptor_size);
  track->impl.uuid = uuid;
  PerfettoHeapBufferCopyContent(hb, &writer.writer, track->impl.descriptor,
                                track->impl.descriptor_size);
  PerfettoHeapBufferDestroy(hb, &writer.writer);
}

static inline void PerfettoTeRegisteredTrackUnregister(
    struct PerfettoTeRegisteredTrack* track) {
  free(track->impl.descriptor);
  track->impl.descriptor = PERFETTO_NULLPTR;
  track->impl.descriptor_size = 0;
}

struct PerfettoTeFlow {
  uint64_t id;
};

static inline struct PerfettoTeFlow PerfettoTeProcessScopedFlow(uint64_t id) {
  struct PerfettoTeFlow ret;
  ret.id = id ^ perfetto_te_process_track_uuid;
  return ret;
}

static inline struct PerfettoTeFlow PerfettoTeGlobalFlow(uint64_t id) {
  struct PerfettoTeFlow ret;
  ret.id = id;
  return ret;
}

static inline struct PerfettoTeRegisteredCategory
PerfettoTeRegisteredDynamicCategory(void) {
  struct PerfettoTeRegisteredCategory ret = {perfetto_te_all_categories_enabled,
                                             perfetto_te_all_categories,
                                             {PERFETTO_NULLPTR, 0},
                                             PERFETTO_NULLPTR};
  return ret;
}

// Iterator for all the active instances (on this thread) of a data source type.
struct PerfettoTeLlIterator {
  struct PerfettoTeLlImplIterator impl;
};

static inline struct PerfettoTeLlIterator PerfettoTeLlStartSlowPath(
    struct PerfettoTeRegisteredCategory* cat,
    struct PerfettoTeTimestamp* ts) {
  struct PerfettoTeLlIterator ret;
  ret.impl = PerfettoTeLlImplStart(cat->impl, ts);
  return ret;
}

static inline void PerfettoTeLlNext(struct PerfettoTeRegisteredCategory* cat,
                                    struct PerfettoTeTimestamp* ts,
                                    struct PerfettoTeLlIterator* iterator) {
  PerfettoTeLlImplNext(cat->impl, ts, &iterator->impl);
}

static inline void PerfettoTeLlBreak(struct PerfettoTeRegisteredCategory* cat,
                                     struct PerfettoTeLlIterator* iterator) {
  if (iterator->impl.ds.tracer) {
    PerfettoTeLlImplBreak(cat->impl, &iterator->impl);
  }
}

static inline bool PerfettoTeLlDynCatEnabled(
    struct PerfettoTeLlIterator* iterator,
    const struct PerfettoTeCategoryGroup* dyn_cat) {
  return PerfettoTeLlImplDynCatEnabled(iterator->impl.ds.tracer,
                                       iterator->impl.ds.inst_id, dyn_cat);
}

static inline struct PerfettoPbMsgWriter PerfettoTeLlNewPacket(
    struct PerfettoTeLlIterator* iterator) {
  struct PerfettoPbMsgWriter ret;
  ret.writer = PerfettoDsTracerImplNewPacket(iterator->impl.ds.tracer);
  return ret;
}

static inline void PerfettoTeLlFinishPacket(
    struct PerfettoTeLlIterator* iterator,
    struct PerfettoPbMsg* msg) {
  PerfettoPbMsgFinalize(msg);
  PerfettoDsTracerImplFinishPacket(iterator->impl.ds.tracer,
                                   &msg->writer->writer);
}

static inline void PerfettoTeLlFlushPacket(
    struct PerfettoTeLlIterator* iterator) {
  PerfettoDsTracerImplFlush(iterator->impl.ds.tracer, PERFETTO_NULLPTR,
                            PERFETTO_NULLPTR);
}

static inline bool PerfettoTeLlTrackSeen(struct PerfettoTeLlImplIncr* incr,
                                         uint64_t uuid) {
  return PerfettoTeLlImplTrackSeen(incr, uuid);
}

static inline uint64_t PerfettoTeLlIntern(struct PerfettoTeLlImplIncr* incr,
                                          int32_t type,
                                          const void* data,
                                          size_t data_size,
                                          bool* seen) {
  return PerfettoTeLlImplIntern(incr, type, data, data_size, seen);
}

static inline void PerfettoTeLlInternRegisteredCat(
    struct PerfettoTeLlImplIncr* incr,
    struct PerfettoPbMsg* msg,
    struct PerfettoPbMsg* interned,
    bool* started_nested,
    struct PerfettoTeRegisteredCategory* reg_cat) {
  if (!reg_cat->cat_iids) {
    return;
  }

  for (size_t i = 0; i < reg_cat->group.n_cats; i++) {
    uint64_t* static_iid = &reg_cat->cat_iids[i];
    bool seen;
    PerfettoTeLlIntern(incr, PERFETTO_I_PROTOS_INTERNED_DATA_EVENT_CATEGORIES,
                       static_iid, sizeof(*static_iid), &seen);
    if (!seen) {
      struct PerfettoPbMsg event_category;
      if (!*started_nested) {
        PerfettoPbMsgBeginNested(msg, interned,
                                 PERFETTO_I_PROTOS_TRACE_PACKET_INTERNED_DATA);
        *started_nested = true;
      }

      PerfettoPbMsgBeginNested(
          interned, &event_category,
          PERFETTO_I_PROTOS_INTERNED_DATA_EVENT_CATEGORIES);
      PerfettoPbMsgAppendType0Field(
          &event_category, PERFETTO_I_PROTOS_EVENT_CATEGORY_IID, *static_iid);
      PerfettoPbMsgAppendCStrField(&event_category,
                                   PERFETTO_I_PROTOS_EVENT_CATEGORY_NAME,
                                   reg_cat->group.cats[i]->name);
      PerfettoPbMsgEndNested(interned);
    }
  }
}

static inline void PerfettoTeLlWriteRegisteredCat(
    struct PerfettoPbMsg* te,
    struct PerfettoTeRegisteredCategory* reg_cat) {
  if (reg_cat->cat_iids) {
    for (size_t i = 0; i < reg_cat->group.n_cats; i++) {
      PerfettoPbMsgAppendType0Field(te,
                                    PERFETTO_I_PROTOS_TRACK_EVENT_CATEGORY_IIDS,
                                    reg_cat->cat_iids[i]);
    }
  } else {
    for (size_t i = 0; i < reg_cat->group.n_cats; i++) {
      PerfettoPbMsgAppendCStrField(te, PERFETTO_I_PROTOS_TRACK_EVENT_CATEGORIES,
                                   reg_cat->group.cats[i]->name);
    }
  }
}

static inline void PerfettoTeLlWriteDynamicCat(
    struct PerfettoPbMsg* te,
    struct PerfettoTeCategoryGroup* dyn_cat,
    int32_t type) {
  if (dyn_cat && type != PERFETTO_TE_TYPE_SLICE_END &&
      type != PERFETTO_TE_TYPE_COUNTER) {
    for (size_t i = 0; i < dyn_cat->n_cats; i++) {
      PerfettoPbMsgAppendCStrField(te, PERFETTO_I_PROTOS_TRACK_EVENT_CATEGORIES,
                                   dyn_cat->cats[i]->name);
    }
  }
}

static inline uint64_t PerfettoTeLlInternEventName(
    struct PerfettoTeLlImplIncr* incr,
    struct PerfettoPbMsg* msg,
    struct PerfettoPbMsg* interned,
    bool* started_nested,
    const char* name) {
  uint64_t iid = 0;
  if (name) {
    bool seen;
    iid = PerfettoTeLlIntern(incr, PERFETTO_I_PROTOS_INTERNED_DATA_EVENT_NAMES,
                             name, strlen(name), &seen);
    if (!seen) {
      struct PerfettoPbMsg event_name;
      if (!*started_nested) {
        PerfettoPbMsgBeginNested(msg, interned,
                                 PERFETTO_I_PROTOS_TRACE_PACKET_INTERNED_DATA);
        *started_nested = true;
      }
      PerfettoPbMsgBeginNested(interned, &event_name,
                               PERFETTO_I_PROTOS_INTERNED_DATA_EVENT_NAMES);
      PerfettoPbMsgAppendType0Field(&event_name,
                                    PERFETTO_I_PROTOS_EVENT_NAME_IID, iid);
      PerfettoPbMsgAppendCStrField(&event_name,
                                   PERFETTO_I_PROTOS_EVENT_NAME_NAME, name);
      PerfettoPbMsgEndNested(interned);
    }
  }
  return iid;
}

static inline void PerfettoTeLlWriteEventName(struct PerfettoPbMsg* te,
                                              const char* name) {
  if (name) {
    PerfettoPbMsgAppendCStrField(te, PERFETTO_I_PROTOS_TRACK_EVENT_NAME, name);
  }
}

static inline void PerfettoTeLlWriteInternedEventName(struct PerfettoPbMsg* te,
                                                      uint64_t iid) {
  if (iid != 0) {
    PerfettoPbMsgAppendType0Field(te, PERFETTO_I_PROTOS_TRACK_EVENT_NAME_IID,
                                  iid);
  }
}

static inline void PerfettoTeLlWriteTimestamp(
    struct PerfettoPbMsg* tp,
    const struct PerfettoTeTimestamp* ts,
    struct PerfettoTeLlImplTls* tls,
    struct PerfettoTeLlImplIncr* incr) {
#ifdef __linux__
#define PERFETTO_I_CLOCK_INCREMENTAL_UNDERNEATH PERFETTO_TE_TIMESTAMP_TYPE_BOOT
#else
#define PERFETTO_I_CLOCK_INCREMENTAL_UNDERNEATH \
  PERFETTO_TE_TIMESTAMP_TYPE_MONOTONIC
#endif
  uint32_t clock_id = ts->clock_id;
  if (tls->default_clock_id != PERFETTO_TE_TIMESTAMP_TYPE_INCREMENTAL &&
      clock_id == PERFETTO_TE_TIMESTAMP_TYPE_INCREMENTAL) {
    clock_id = tls->default_clock_id;
  }
  if (clock_id == PERFETTO_TE_TIMESTAMP_TYPE_INCREMENTAL) {
    if (incr->last_timestamp_ns <= ts->value) {
      uint64_t diff = ts->value - incr->last_timestamp_ns;
      PerfettoPbMsgAppendType0Field(
          tp, PERFETTO_I_PROTOS_TRACE_PACKET_TIMESTAMP,
          tls->timestamp_unit_multiplier == 1
              ? diff
              : diff / tls->timestamp_unit_multiplier);
      incr->last_timestamp_ns = ts->value;
    } else {
      PerfettoPbMsgAppendType0Field(
          tp, PERFETTO_I_PROTOS_TRACE_PACKET_TIMESTAMP,
          tls->timestamp_unit_multiplier == 1
              ? ts->value
              : ts->value / tls->timestamp_unit_multiplier);
      PerfettoPbMsgAppendType0Field(
          tp, PERFETTO_I_PROTOS_TRACE_PACKET_TIMESTAMP_CLOCK_ID,
          tls->timestamp_unit_multiplier == 1
              ? PERFETTO_I_CLOCK_INCREMENTAL_UNDERNEATH
              : PERFETTO_TE_TIMESTAMP_TYPE_ABSOLUTE);
    }
  } else if (clock_id == tls->default_clock_id) {
    PerfettoPbMsgAppendType0Field(
        tp, PERFETTO_I_PROTOS_TRACE_PACKET_TIMESTAMP,
        tls->timestamp_unit_multiplier == 1
            ? ts->value
            : ts->value / tls->timestamp_unit_multiplier);
  } else {
    PerfettoPbMsgAppendType0Field(tp, PERFETTO_I_PROTOS_TRACE_PACKET_TIMESTAMP,
                                  ts->value);
    PerfettoPbMsgAppendType0Field(
        tp, PERFETTO_I_PROTOS_TRACE_PACKET_TIMESTAMP_CLOCK_ID, clock_id);
  }
}

static inline uint64_t PerfettoTeLlInternDbgArgName(
    struct PerfettoTeLlImplIncr* incr,
    struct PerfettoPbMsg* msg,
    struct PerfettoPbMsg* interned,
    bool* started_nested,
    const char* name) {
  uint64_t iid = 0;
  if (name) {
    bool seen;
    iid = PerfettoTeLlIntern(
        incr, PERFETTO_I_PROTOS_INTERNED_DATA_DEBUG_ANNOTATION_NAMES, name,
        strlen(name), &seen);
    if (!seen) {
      struct PerfettoPbMsg event_name;
      if (!*started_nested) {
        PerfettoPbMsgBeginNested(msg, interned,
                                 PERFETTO_I_PROTOS_TRACE_PACKET_INTERNED_DATA);
        *started_nested = true;
      }
      PerfettoPbMsgBeginNested(interned, &event_name,
                               PERFETTO_I_PROTOS_INTERNED_DATA_EVENT_NAMES);
      PerfettoPbMsgAppendType0Field(&event_name,
                                    PERFETTO_I_PROTOS_EVENT_NAME_IID, iid);
      PerfettoPbMsgAppendCStrField(&event_name,
                                   PERFETTO_I_PROTOS_EVENT_NAME_NAME, name);
      PerfettoPbMsgEndNested(interned);
    }
  }
  return iid;
}

#endif  // INCLUDE_PERFETTO_PUBLIC_TRACK_EVENT_H_
