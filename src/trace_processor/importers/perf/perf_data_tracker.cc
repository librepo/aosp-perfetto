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
namespace perf_importer {

PerfDataTracker::~PerfDataTracker() = default;

PerfDataTracker::PerfSample PerfDataTracker::ParseSample(
    perfetto::trace_processor::perf_importer::Reader& reader) {
  uint64_t sample_type = common_sample_type();
  PerfDataTracker::PerfSample sample;

  if (sample_type & PERF_SAMPLE_IDENTIFIER) {
    reader.ReadOptional(sample.id);
    if (auto attr = Find(*sample.id); attr) {
      sample_type = attr->sample_type;
    }
    PERFETTO_FATAL("No attr for sample_id: %lu", *sample.id);
  }

  if (sample_type & PERF_SAMPLE_IP) {
    reader.Skip<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_TID) {
    reader.ReadOptional(sample.pid);
    reader.ReadOptional(sample.tid);
  }

  if (sample_type & PERF_SAMPLE_TIME) {
    reader.ReadOptional(sample.ts);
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
    reader.ReadOptional(sample.cpu);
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
    uint64_t vec_size;
    reader.Read(vec_size);
    PERFETTO_DCHECK(vec_size < 1000);

    sample.callchain.resize(vec_size);
    reader.ReadVector(sample.callchain);
  }

  return sample;
}
}  // namespace perf_importer
}  // namespace trace_processor
}  // namespace perfetto
