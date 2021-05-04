/*
 * Copyright (C) 2021 The Android Open Source Project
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

#include "test/gtest_and_gmock.h"

#include <random>

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/protozero/proto_utils.h"
#include "src/base/test/utils.h"
#include "src/protozero/filtering/message_filter.h"

#include "protos/perfetto/trace/trace.pb.h"

// TODO test signed to unsigned promotion bugs.

namespace protozero {

namespace {

// It processes a real test trace with a real filter. The filter has been
// obtained from the full upstream perfetto proto (+ re-adding the for_testing
// field which got removed after adding most test traces). This covers the most
// complex case of filtering a real trace with a filter that allows all possible
// fields, hence re-entering deeply in most nested fields.
TEST(MessageFilterTest, LargeTrace25MB) {
  std::string original_data;
  static const char kTestTrace[] = "test/data/chrome_memory_snapshot.pftrace";

  perfetto::base::ReadFile(perfetto::base::GetTestDataPath(kTestTrace),
                           &original_data);
  ASSERT_GT(original_data.size(), 0u);

  static const char kTestFilter[] = "test/data/full_trace_filter.bytecode";
  std::string filter;
  perfetto::base::ReadFile(kTestFilter, &filter);
  ASSERT_GT(filter.size(), 0u);

  MessageFilter filt;
  ASSERT_TRUE(filt.LoadFilterBytecode(
      reinterpret_cast<const uint8_t*>(filter.data()), filter.size()));

  // Pass the trace in input splitting it in slices of arbitrary size.
  for (size_t i = 0; i < original_data.size(); ) {
    std::minstd_rand0 rnd_engine(0);
    size_t slice_size = rnd_engine() % 4096;
    slice_size = std::min(slice_size, original_data.size() - i);
    const auto* data = reinterpret_cast<const uint8_t*>(original_data.data());
    filt.Update(data + i, slice_size);
    i += slice_size;
  }
  auto slices = filt.Finish();

  // Rejoin the filtered output in one string so we can pass it to the official
  // protobuf deserializer.
  std::string filtered_data;
  for (auto& it : slices) {
    const char* start = reinterpret_cast<const char*>(it.data.get());
    filtered_data.append(start, it.size);
  }
  // PERFETTO_LOG("Orig: %zu, filtered: %zu", original_data.size(),
  //              filtered_data.size());

  EXPECT_GT(filtered_data.size(), 0u);
  EXPECT_LE(filtered_data.size(), original_data.size());

  perfetto::protos::Trace original_trace;
  ASSERT_TRUE(original_trace.ParseFromString(original_data));

  perfetto::protos::Trace filtered_trace;
  ASSERT_TRUE(filtered_trace.ParseFromArray(
      filtered_data.data(), static_cast<int>(filtered_data.size())));

  // Check that the re-serialized traces are identical.
  std::string original_ser = original_trace.SerializeAsString();
  std::string filter_ser = filtered_trace.SerializeAsString();

  EXPECT_EQ(filtered_trace.packet_size(), original_trace.packet_size());

  // Don't use EXPECT_EQ, the string is too big (~25MB). If this check fails,
  // the gtest diffing algorithm will take several minutes to compute the diff.
  // That would mistakenly look like a CI or timing-related issue as the gtest
  // would fail due to timeout.
  // If this check fails, use base::HexDump() to investigate.
  EXPECT_TRUE(original_ser == filter_ser);
}

TEST(MessageFilterTest, FieldUsageMap) {
  std::string original_data;
  perfetto::base::ReadFile(
      perfetto::base::GetTestDataPath("test/data/example_android_trace_30s.pb"),
      &original_data);
  ASSERT_GT(original_data.size(), 0u);

  std::string filter;
  perfetto::base::ReadFile("/tmp/ff", &filter);
  ASSERT_GT(filter.size(), 0u);

  MessageFilter filt;
  filt.enable_field_usage_tracking(true);
  ASSERT_TRUE(filt.LoadFilterBytecode(
      reinterpret_cast<const uint8_t*>(filter.data()), filter.size()));
  filt.Update(reinterpret_cast<const uint8_t*>(original_data.data()),
              original_data.size());
  // for (char c : original_data)
  //   filt.Push(static_cast<uint8_t>(c));
  filt.Finish();

  std::map<std::string, uint32_t> sorted_usage_map;
  for (const auto& it : filt.field_usage()) {
    const uint8_t* ptr = reinterpret_cast<const uint8_t*>(it.first.data());
    const uint8_t* end = ptr + it.first.size();
    std::string path_str;
    while (ptr < end) {
      uint64_t field_id = 0;
      const uint8_t* next = proto_utils::ParseVarInt(ptr, end, &field_id);
      EXPECT_NE(next, ptr);
      ptr = next;
      path_str.append(".");
      path_str.append(std::to_string(field_id));
    }
    sorted_usage_map[path_str] = it.second;
  }

  for (const auto& it : sorted_usage_map) {
    PERFETTO_LOG("%s: %u", it.first.c_str(), it.second);
  }
}

}  // namespace
}  // namespace protozero
