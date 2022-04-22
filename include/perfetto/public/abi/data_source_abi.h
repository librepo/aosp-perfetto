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

#ifndef INCLUDE_PERFETTO_PUBLIC_ABI_DATA_SOURCE_ABI_H_
#define INCLUDE_PERFETTO_PUBLIC_ABI_DATA_SOURCE_ABI_H_

#include <stdbool.h>
#include <stdint.h>

#include "perfetto/public/abi/atomic.h"
#include "perfetto/public/abi/export.h"
#include "perfetto/public/abi/stream_writer_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

// Internal representation of a data source type.
struct PerfettoDsTypeImpl;

// Internal thread local state of a data source type.
struct PerfettoDsTypeTlsImpl;

// Internal thread local state of a data source instance used for tracing.
struct PerfettoDsTracerImpl;

// A global atomic boolean that's always false.
extern PERFETTO_SDK_EXPORT PERFETTO_ATOMIC(bool) perfetto_atomic_false;

// There can be more than one data source instance for each data source type.
// This index identifies one of them.
typedef uint32_t PerfettoInstanceIndex;

// Creates a data source type.
//
// The data source type needs to be registered later with
// PerfettoDsTypeImplRegister().
PERFETTO_SDK_EXPORT struct PerfettoDsTypeImpl* PerfettoDsTypeImplCreate(void);

// Called when a data source instance of a specific type is created. `ds_config`
// points to a serialized perfetto.protos.DataSourceConfig message,
// `ds_config_size` bytes long. `user_arg` is the value passed to
// PerfettoDsTypeImplSetCbUserArg().
typedef void* (*PerfettoDsTypeOnSetupCb)(PerfettoInstanceIndex inst_id,
                                         void* ds_config,
                                         size_t ds_config_size,
                                         void* user_arg);

// Called when tracing starts for a data source instance. `user_arg` is the
// value passed to PerfettoDsTypeImplSetCbUserArg(). `inst_ctx` is the return
// value of PerfettoDsTypeOnSetupCb.
typedef void (*PerfettoDsTypeOnStartCb)(PerfettoInstanceIndex inst_id,
                                        void* user_arg,
                                        void* inst_ctx);

// Internal handle used to perform operations from the OnStop callback.
struct PerfettoDsTypeOnStopArgs;

// Internal handle used to signal when the data source stop operation is
// complete.
struct PerfettoDsTypeAsyncStopper;

// Tells the tracing service to postpone the stopping of a data source instance.
// The returned handle can be used to signal the tracing service when the data
// source instance can be stopped.
PERFETTO_SDK_EXPORT struct PerfettoDsTypeAsyncStopper*
PerfettoDsTypeOnStopArgsPostpone(struct PerfettoDsTypeOnStopArgs*);

// Tells the tracing service to stop a data source instance (whose stop
// operation was previously postponed with PerfettoDsTypeOnStopArgsPostpone).
PERFETTO_SDK_EXPORT void PerfettoDsTypeStopDone(
    struct PerfettoDsTypeAsyncStopper*);

// Called when tracing stops for a data source instance. `user_arg` is the value
// passed to PerfettoDsTypeImplSetCbUserArg(). `inst_ctx` is the return value of
// PerfettoDsTypeOnSetupCb. `args` can be used to postpone stopping this data
// source instance.
typedef void (*PerfettoDsTypeOnStopCb)(PerfettoInstanceIndex inst_id,
                                       void* user_arg,
                                       void* inst_ctx,
                                       struct PerfettoDsTypeOnStopArgs* args);

// Creates custom state for instance `inst_id`. `user_arg` is the value
// passed to PerfettoDsTypeImplSetCbUserArg().
typedef void* (*PerfettoDsTypeOnCreateCustomState)(
    PerfettoInstanceIndex inst_id,
    struct PerfettoDsTracerImpl* tracer,
    void* user_arg);

// Deletes the previously created custom state `obj`.
typedef void (*PerfettoDsTypeOnDeleteCustomState)(void* obj);

// Setters for callbacks: can not be called after PerfettoDsTypeImplRegister().

PERFETTO_SDK_EXPORT void PerfettoDsTypeImplSetOnSetupCallback(
    struct PerfettoDsTypeImpl*,
    PerfettoDsTypeOnSetupCb);

PERFETTO_SDK_EXPORT void PerfettoDsTypeImplSetOnStartCallback(
    struct PerfettoDsTypeImpl*,
    PerfettoDsTypeOnStartCb);

PERFETTO_SDK_EXPORT void PerfettoDsTypeImplSetOnStopCallback(
    struct PerfettoDsTypeImpl*,
    PerfettoDsTypeOnStopCb);

// Callbacks for custom per instance thread local state.
PERFETTO_SDK_EXPORT void PerfettoDsTypeImplSetOnCreateTls(
    struct PerfettoDsTypeImpl*,
    PerfettoDsTypeOnCreateCustomState);

PERFETTO_SDK_EXPORT void PerfettoDsTypeImplSetOnDeleteTls(
    struct PerfettoDsTypeImpl*,
    PerfettoDsTypeOnDeleteCustomState);

// Callbacks for custom per instance thread local incremental state.
PERFETTO_SDK_EXPORT void PerfettoDsTypeImplSetOnCreateIncr(
    struct PerfettoDsTypeImpl*,
    PerfettoDsTypeOnCreateCustomState);

PERFETTO_SDK_EXPORT void PerfettoDsTypeImplSetOnDeleteIncr(
    struct PerfettoDsTypeImpl*,
    PerfettoDsTypeOnDeleteCustomState);

// Stores the `user_arg` that's going to be passed later to the callbacks for
// this data source type.
PERFETTO_SDK_EXPORT void PerfettoDsTypeImplSetCbUserArg(
    struct PerfettoDsTypeImpl*,
    void* user_arg);

// Registers the `*ds_type_impl` data source type.
//
// `**enabled_ptr` will be set to true when the data source type has been
// enabled.
//
// `descriptor` should point to a serialized
// perfetto.protos.DataSourceDescriptor message, `descriptor_size` bytes long.
//
// Returns `true` in case of success, `false` in case of failure (in which case
// `ds_type_impl is invalid`).
PERFETTO_SDK_EXPORT bool PerfettoDsTypeImplRegister(
    struct PerfettoDsTypeImpl* ds_type_impl,
    PERFETTO_ATOMIC(PERFETTO_ATOMIC(bool) *) * enabled_ptr,
    void* descriptor,
    size_t descriptor_size);

// Updates the descriptor the `*ds_type_impl` data source type.
//
// `descriptor` should point to a serialized
// perfetto.protos.DataSourceDescriptor message, `descriptor_size` bytes long.
PERFETTO_SDK_EXPORT void PerfettoDsTypeImplUpdateDescriptor(
    struct PerfettoDsTypeImpl* ds_type_impl,
    void* descriptor,
    size_t descriptor_size);

// Tries to get the `inst_ctx` returned by PerfettoDsTypeOnSetupCb() for the
// instance with index `inst_id`.
//
// If successful, returns a non-null pointer and acquires a lock, which must be
// released with PerfettoDsTypeImplReleaseInstanceLocked.
//
// If unsuccessful (because the instance was destroyed in the meantime) or if
// PerfettoDsTypeOnSetupCb() returned a null value, returns null and does not
// acquire any lock.
PERFETTO_SDK_EXPORT void* PerfettoDsTypeImplGetInstanceLocked(
    struct PerfettoDsTypeImpl* ds_type_impl,
    PerfettoInstanceIndex inst_id);

// Releases a lock previouly acquired by a PerfettoDsTypeImplGetInstanceLocked()
// call, which must have returned a non null value.
PERFETTO_SDK_EXPORT void PerfettoDsTypeImplReleaseInstanceLocked(
    struct PerfettoDsTypeImpl* ds_type_impl,
    PerfettoInstanceIndex inst_id);

// Gets the data source thread local instance custom state created by
// the `on_create_tls_cb` callback.
PERFETTO_SDK_EXPORT void* PerfettoDsTypeImplGetCustomTls(
    struct PerfettoDsTypeImpl* ds_type_impl,
    struct PerfettoDsTracerImpl* tracer,
    PerfettoInstanceIndex inst_id);

// Gets the data source thread local instance incremental state created by
// the `on_create_tls_cb` callback.
PERFETTO_SDK_EXPORT void* PerfettoDsTypeImplGetIncrementalState(
    struct PerfettoDsTypeImpl* ds_type_impl,
    struct PerfettoDsTracerImpl* tracer,
    PerfettoInstanceIndex inst_id);

// Iterator for all the active instances (on this thread) of a data source type.
struct PerfettoDsTypeImplTracerIterator {
  // Instance id.
  PerfettoInstanceIndex inst_id;
  // Caches a pointer to the internal thread local state of the data source
  // type.
  struct PerfettoDsTypeTlsImpl* tls;
  // Pointer to the object used to output trace packet. When nullptr, the
  // iteration is over.
  struct PerfettoDsTracerImpl* tracer;
};

// Start iterating over all the active instances of the data source type
// (`ds_type_impl`).
//
// If the returned tracer is not nullptr, the user must continue the iteration
// with PerfettoDsTypeImplTraceIterateNext(), until it is. The iteration can
// only be interrupted early by calling PerfettoDsTypeImplTraceIterateBreak().
PERFETTO_SDK_EXPORT struct PerfettoDsTypeImplTracerIterator
PerfettoDsTypeImplTraceIterateStart(struct PerfettoDsTypeImpl* ds_type_impl);

// Advances the iterator to the next active instance of the data source type
// (`ds_type_impl`).
//
// The user must call PerfettoDsTypeImplTraceIterateNext(), until it returns a
// nullptr tracer. The iteration can only be interrupted early by calling
// PerfettoDsTypeImplTraceIterateBreak().
PERFETTO_SDK_EXPORT void PerfettoDsTypeImplTraceIterateNext(
    struct PerfettoDsTypeImpl* ds_type_impl,
    struct PerfettoDsTypeImplTracerIterator* iterator);

// Prematurely interrupts iteration over all the active instances of the data
// source type (`ds_type_impl`).
PERFETTO_SDK_EXPORT void PerfettoDsTypeImplTraceIterateBreak(
    struct PerfettoDsTypeImpl* ds_type_impl,
    struct PerfettoDsTypeImplTracerIterator* iterator);

// Creates a new trace packet on `tracer`. Returns a stream writer that can be
// used to write data to the packet. The caller must use
// PerfettoDsTracerImplFinishPacket() when done.
PERFETTO_SDK_EXPORT struct PerfettoStreamWriter PerfettoDsTracerImplNewPacket(
    struct PerfettoDsTracerImpl* tracer);

// Signals that the trace packets created previously on `tracer` with
// PerfettoDsTracerImplNewPacket(), has been fully written.
//
// `writer` should point to the writer returned by
// PerfettoDsTracerImplNewPacket() and cannot be used anymore after this call.
PERFETTO_SDK_EXPORT void PerfettoDsTracerImplFinishPacket(
    struct PerfettoDsTracerImpl* tracer,
    struct PerfettoStreamWriter* writer);

// Called when a flush request is complete.
typedef void (*PerfettoDsTracerOnFlushCb)(void* ctx);

// Forces a commit of the thread-local tracing data written so far to the
// service.
//
// If `cb` is not NULL, it is called (with `ctx`), when flushing is complete. It
// may never be called (e.g. if the tracing service disconnects).
//
// This is almost never required (tracing data is periodically committed as
// trace pages are filled up) and has a non-negligible performance hit.
PERFETTO_SDK_EXPORT void PerfettoDsTracerImplFlush(
    struct PerfettoDsTracerImpl* tracer,
    PerfettoDsTracerOnFlushCb cb,
    void* ctx);

#ifdef __cplusplus
}
#endif

#endif  // INCLUDE_PERFETTO_PUBLIC_ABI_DATA_SOURCE_ABI_H_
