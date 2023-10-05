/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/trace_processor/importers/perf/perf_data_tracker.h"
namespace perfetto {
namespace trace_processor {

PerfDataTracker::~PerfDataTracker() = default;

PerfDataTracker::PerfSample PerfDataTracker::ParseSample(
    perfetto::trace_processor::perf_utils::BlobReader& reader,
    uint64_t sample_offset) {
  uint64_t sample_type = common_sample_type();
  reader.set_offset(sample_offset);
  PerfDataTracker::PerfSample sample;

  if (sample_type & PERF_SAMPLE_IDENTIFIER) {
    uint64_t id = reader.Read<uint64_t>();
    sample.id = id;
    if (auto attr = Find(id); attr) {
      sample_type = attr->sample_type;
    }
    PERFETTO_FATAL("No attr for sample_id: %lu", id);
  }

  if (sample_type & PERF_SAMPLE_IP) {
    reader.Skip<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_TID) {
    sample.pid = reader.Read<uint32_t>();
    sample.tid = reader.Read<uint32_t>();
  }

  if (sample_type & PERF_SAMPLE_TIME) {
    sample.ts = reader.Read<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_ADDR) {
    reader.Skip<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_ID) {
    reader.Skip<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_STREAM_ID) {
    reader.Skip<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_CPU) {
    sample.cpu = reader.Read<uint32_t>();
    // Ignore next uint32_t res
    reader.Skip<uint32_t>();
  }

  if (sample_type & PERF_SAMPLE_PERIOD) {
    reader.Skip<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_READ) {
    PERFETTO_FATAL("PERF_SAMPLE_READ not supported");
  }

  if (sample_type & PERF_SAMPLE_CALLCHAIN) {
    uint64_t vec_size = reader.Read<uint64_t>();
    sample.callchain = reader.ReadVector<uint64_t>(vec_size);
  }

  return sample;
}
}  // namespace trace_processor
}  // namespace perfetto
