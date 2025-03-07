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

#ifndef INCLUDE_PERFETTO_TRACE_PROCESSOR_READ_TRACE_H_
#define INCLUDE_PERFETTO_TRACE_PROCESSOR_READ_TRACE_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "perfetto/base/export.h"
#include "perfetto/base/status.h"

namespace perfetto::trace_processor {

class TraceProcessor;

// Reads the file at `filename` and parses the contents into the trace processor
// instance `tp`.
//
// `progress_callback` is an optional callback used to receive progress updates
// on how many bytes have been parsed so far.
base::Status PERFETTO_EXPORT_COMPONENT ReadTrace(
    TraceProcessor* tp,
    const char* filename,
    const std::function<void(uint64_t parsed_size)>& progress_callback =
        [](uint64_t) {});

// Reads the contents of the file at `fd` and parses the contents into the trace
// processor instance `tp`.
//
// *IMPORTANT*: this function *does not* take ownership of `fd`. It's up to the
// caller to close `fd` after this function returns.
//
// `progress_callback` is an optional callback used to receive progress updates
// on how many bytes have been parsed so far.
base::Status PERFETTO_EXPORT_COMPONENT ReadTrace(
    TraceProcessor* tp,
    int fd,
    const std::function<void(uint64_t parsed_size)>& progress_callback =
        [](uint64_t) {});

base::Status PERFETTO_EXPORT_COMPONENT
DecompressTrace(const uint8_t* data, size_t size, std::vector<uint8_t>* output);

}  // namespace perfetto::trace_processor

#endif  // INCLUDE_PERFETTO_TRACE_PROCESSOR_READ_TRACE_H_
