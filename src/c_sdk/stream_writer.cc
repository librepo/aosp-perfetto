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

#include "perfetto/c_sdk/stream_writer.h"

#include <algorithm>

#include "perfetto/base/compiler.h"
#include "perfetto/c_sdk/abi/stream_writer.h"
#include "perfetto/protozero/contiguous_memory_range.h"
#include "perfetto/protozero/scattered_stream_writer.h"
#include "src/c_sdk/stream_writer.h"

void protozero_stream_writer_update_write_ptr(
    struct protozero_stream_writer* w) {
  auto* sw = reinterpret_cast<protozero::ScatteredStreamWriter*>(w->impl);
  sw->set_write_ptr(w->write_ptr);
}

void protozero_stream_writer_new_chunk(struct protozero_stream_writer* w) {
  auto* sw = reinterpret_cast<protozero::ScatteredStreamWriter*>(w->impl);
  sw->set_write_ptr(w->write_ptr);
  sw->Extend();
  perfetto::c_sdk::UpdateStreamWriter(*sw, w);
}

uint8_t* protozero_stream_writer_new_nonzero_varint_patch(
    struct protozero_stream_writer* w,
    uint8_t* to_patch) {
  auto* sw = reinterpret_cast<protozero::ScatteredStreamWriter*>(w->impl);
  memset(to_patch, 0, PROTOZERO_VARINT_PATCH_SIZE);
  return sw->NewVarIntNonZeroPatch(to_patch);
}

void protozero_stream_writer_append_bytes_slowpath(
    struct protozero_stream_writer* w,
    const uint8_t* src,
    size_t size) {
  auto* sw = reinterpret_cast<protozero::ScatteredStreamWriter*>(w->impl);
  sw->set_write_ptr(w->write_ptr);
  sw->WriteBytesSlowPath(src, size);
  perfetto::c_sdk::UpdateStreamWriter(*sw, w);
}

void protozero_stream_writer_reserve_bytes_slowpath(
    struct protozero_stream_writer* w,
    size_t size) {
  auto* sw = reinterpret_cast<protozero::ScatteredStreamWriter*>(w->impl);
  sw->set_write_ptr(w->write_ptr);
  sw->ReserveBytes(size);
  perfetto::c_sdk::UpdateStreamWriter(*sw, w);
}
