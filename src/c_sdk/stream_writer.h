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

#ifndef SRC_C_SDK_STREAM_WRITER_H_
#define SRC_C_SDK_STREAM_WRITER_H_

#include "perfetto/c_sdk/abi/stream_writer.h"
#include "perfetto/protozero/scattered_stream_writer.h"

namespace perfetto {
namespace c_sdk {

// Copies the visible state from `sw` to `*w`.
inline void UpdateStreamWriter(const protozero::ScatteredStreamWriter& sw,
                               struct protozero_stream_writer* w) {
  w->begin = sw.cur_range().begin;
  w->end = sw.cur_range().end;
  w->write_ptr = sw.write_ptr();
  w->written_previously = sw.written_previously();
}

}  // namespace c_sdk
}  // namespace perfetto

#endif  // SRC_C_SDK_STREAM_WRITER_H_
