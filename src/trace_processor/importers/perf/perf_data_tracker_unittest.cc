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

#include <stddef.h>
#include <cstring>
#include <memory>
#include <vector>

#include "perfetto/base/build_config.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace perf_importer {

namespace {
struct SampleWithoutId {
  uint32_t pid;
  uint32_t tid;
  uint64_t ts;
  uint32_t cpu;
  uint64_t callchain_size;
  std::vector<uint64_t> callchain;
};

struct SampleWithId {
  uint64_t identifier;
  uint32_t pid;
  uint32_t tid;
  uint64_t ts;
  uint64_t id;
  uint32_t cpu;
  uint64_t callchain_size;
  std::vector<uint64_t> callchain;
};
}  // namespace

TEST(PerfDataTrackerUnittest, ComputeCommonSampleType) {
  TraceProcessorContext context;
  PerfDataTracker* tracker = PerfDataTracker::GetOrCreate(&context);

  PerfDataTracker::AttrAndIds attr_and_ids;
  attr_and_ids.attr.sample_type =
      PERF_SAMPLE_CALLCHAIN | PERF_SAMPLE_CPU | PERF_SAMPLE_TIME;
  tracker->PushAttrAndIds(attr_and_ids);

  attr_and_ids.attr.sample_type = PERF_SAMPLE_ADDR | PERF_SAMPLE_CPU;
  tracker->PushAttrAndIds(attr_and_ids);

  tracker->ComputeCommonSampleType();
  EXPECT_TRUE(tracker->common_sample_type() & PERF_SAMPLE_CPU);
  EXPECT_FALSE(tracker->common_sample_type() & PERF_SAMPLE_CALLCHAIN);
}

TEST(PerfDataTrackerUnittest, FindMapping) {
  TraceProcessorContext context;
  context.storage = std::make_unique<TraceStorage>();
  PerfDataTracker* tracker = PerfDataTracker::GetOrCreate(&context);

  PerfDataTracker::Mmap2Record rec;
  rec.filename = "file1";
  rec.num.addr = 1000;
  rec.num.len = 100;
  rec.num.pid = 1;
  tracker->PushMmap2Record(rec);

  rec.num.addr = 2000;
  tracker->PushMmap2Record(rec);

  rec.num.addr = 3000;
  tracker->PushMmap2Record(rec);

  auto res_status = tracker->FindMapping(1, 2050);
  EXPECT_TRUE(res_status.ok());
  EXPECT_EQ(res_status->start, 2000u);
  EXPECT_EQ(res_status->end, 2100u);
}

TEST(PerfDataTrackerUnittest, FindMappingFalse) {
  TraceProcessorContext context;
  context.storage = std::make_unique<TraceStorage>();
  PerfDataTracker* tracker = PerfDataTracker::GetOrCreate(&context);

  PerfDataTracker::Mmap2Record rec;
  rec.filename = "file1";
  rec.num.addr = 1000;
  rec.num.len = 100;
  rec.num.pid = 1;
  tracker->PushMmap2Record(rec);

  auto res_status = tracker->FindMapping(2, 2050);
  EXPECT_FALSE(res_status.ok());
}

TEST(PerfDataTrackerUnittest, ParseSampleWithoutId) {
  TraceProcessorContext context;
  context.storage = std::make_unique<TraceStorage>();
  PerfDataTracker* tracker = PerfDataTracker::GetOrCreate(&context);

  PerfDataTracker::AttrAndIds attr_and_ids;
  attr_and_ids.attr.sample_type = PERF_SAMPLE_CPU | PERF_SAMPLE_TID |
                                  PERF_SAMPLE_CALLCHAIN | PERF_SAMPLE_TIME;
  tracker->PushAttrAndIds(attr_and_ids);
  tracker->ComputeCommonSampleType();

  SampleWithoutId sample;
  sample.cpu = 1;
  sample.pid = 2;
  sample.callchain_size = 3;
  sample.callchain = std::vector<uint64_t>{1, 2, 3};
  sample.ts = 100;

  TraceBlob blob =
      TraceBlob::CopyFrom(static_cast<const void*>(&sample), sizeof(sample));
  Reader reader(TraceBlobView(std::move(blob)));

  auto parsed_sample = tracker->ParseSample(reader);
  EXPECT_TRUE(parsed_sample.ok());
  EXPECT_EQ(sample.callchain.size(), parsed_sample->callchain.size());
  EXPECT_EQ(sample.ts, parsed_sample->ts);
}

TEST(PerfDataTrackerUnittest, ParseSampleWithId) {
  TraceProcessorContext context;
  context.storage = std::make_unique<TraceStorage>();
  PerfDataTracker* tracker = PerfDataTracker::GetOrCreate(&context);

  PerfDataTracker::AttrAndIds attr_and_ids;
  attr_and_ids.attr.sample_type = PERF_SAMPLE_CPU | PERF_SAMPLE_TID |
                                  PERF_SAMPLE_IDENTIFIER | PERF_SAMPLE_ID |
                                  PERF_SAMPLE_CALLCHAIN | PERF_SAMPLE_TIME;
  attr_and_ids.ids.push_back(10);
  tracker->PushAttrAndIds(attr_and_ids);
  tracker->ComputeCommonSampleType();

  SampleWithId sample;
  sample.id = 10;
  sample.identifier = 10;
  sample.cpu = 1;
  sample.pid = 2;
  sample.callchain_size = 3;
  sample.callchain = std::vector<uint64_t>{1, 2, 3};
  sample.ts = 100;

  TraceBlob blob =
      TraceBlob::CopyFrom(static_cast<const void*>(&sample), sizeof(sample));
  Reader reader(TraceBlobView(std::move(blob)));

  auto parsed_sample = tracker->ParseSample(reader);
  EXPECT_TRUE(parsed_sample.ok());
  EXPECT_EQ(sample.callchain.size(), parsed_sample->callchain.size());
  EXPECT_EQ(sample.ts, parsed_sample->ts);
}

}  // namespace perf_importer
}  // namespace trace_processor
}  // namespace perfetto
