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
#include "perfetto/ext/base/temp_file.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/proto_utils.h"
#include "src/base/test/utils.h"
#include "src/protozero/filtering/message_filter.h"
#include "src/protozero/filtering/schema_parser.h"

#include "protos/perfetto/trace/trace.pb.h"

// TODO test signed to unsigned promotion bugs.

namespace protozero {

namespace {

std::vector<uint8_t> Merge(
    const std::vector<MessageFilter::OutputSlice>& slices) {
  std::vector<uint8_t> res;
  for (auto& it : slices)
    res.insert(res.end(), it.data.get(), it.data.get() + it.size);
  return res;
}

// It processes a real test trace with a real filter. The filter has been
// obtained from the full upstream perfetto proto (+ re-adding the for_testing
// field which got removed after adding most test traces). This covers the most
// complex case of filtering a real trace with a filter that allows all possible
// fields, hence re-entering deeply in most nested fields.
TEST(MessageFilterTest, RealTracePassthrough) {
  std::string original_data;
  static const char kTestTrace[] = "test/data/android_log_ring_buffer_mode.pb";

  perfetto::base::ReadFile(perfetto::base::GetTestDataPath(kTestTrace),
                           &original_data);
  ASSERT_GT(original_data.size(), 0u);

  std::string filter;
  static const char kFullTraceFilter[] = "test/data/full_trace_filter.bytecode";
  perfetto::base::ReadFile(kFullTraceFilter, &filter);
  ASSERT_GT(filter.size(), 0u);

  MessageFilter filt;
  ASSERT_TRUE(filt.LoadFilterBytecode(filter.data(), filter.size()));

  // Pass the trace in input splitting it in slices of arbitrary size.
  for (size_t i = 0; i < original_data.size();) {
    std::minstd_rand0 rnd_engine(0);
    size_t slice_size = rnd_engine() % 4096;
    slice_size = std::min(slice_size, original_data.size() - i);
    const auto* data = reinterpret_cast<const uint8_t*>(original_data.data());
    filt.Update(data + i, slice_size);
    i += slice_size;
  }

  auto filtered_data = Merge(filt.Finish());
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

  // Don't use EXPECT_EQ, the string is too big. If this check fails, the gtest
  // diffing algorithm will take several minutes to compute the diff.
  // That would mistakenly look like a CI or timing-related issue as the gtest
  // would fail due to timeout.
  // If this check fails, use base::HexDump() to investigate.
  EXPECT_TRUE(original_ser == filter_ser);
}

TEST(MessageFilterTest, EndToEnd) {
  auto schema = perfetto::base::TempFile::Create();
  static const char kSchema[] = R"(
  syntax = "proto2";
  message FilterSchema {
    message Nested {
      optional fixed32 f32 = 2;
      repeated string ss = 5;
    }
    optional int32 i32 = 1;
    optional string str = 3;
    repeated Nested nest = 6;
  };
  )";

  perfetto::base::WriteAll(*schema, kSchema, strlen(kSchema));
  perfetto::base::FlushFile(*schema);

  SchemaParser parser;
  ASSERT_TRUE(parser.LoadMessageDefinition(schema.path(), "", ""));
  std::string bytecode = parser.GenerateFilterBytecode();
  ASSERT_GT(bytecode.size(), 0u);

  HeapBuffered<Message> msg;
  msg->AppendVarInt(/*field_id=*/1, -1000000000ll);
  msg->AppendVarInt(/*field_id=*/2, 42);
  msg->AppendString(/*field_id=*/3, "foobar");
  msg->AppendFixed(/*field_id=*/4, 10);
  auto* nest = msg->BeginNestedMessage<Message>(/*field_id=*/6);
  nest->AppendFixed(/*field_id=*/1, 10);
  nest->AppendFixed(/*field_id=*/2, static_cast<int32_t>(-2000000000ll));
  nest->AppendString(/*field_id=*/4, "stripped");
  nest->AppendString(/*field_id=*/5, "");
  nest->Finalize();

  MessageFilter flt;
  ASSERT_TRUE(flt.LoadFilterBytecode(bytecode.data(), bytecode.size()));

  std::vector<uint8_t> encoded = msg.SerializeAsArray();
  flt.Update(encoded.data(), encoded.size());
  std::vector<uint8_t> filtered = Merge(flt.Finish());
  ASSERT_LT(filtered.size(), encoded.size());

  ProtoDecoder dec(filtered.data(), filtered.size());
  EXPECT_TRUE(dec.FindField(1).valid());
  EXPECT_EQ(dec.FindField(1).as_int64(), -1000000000ll);

  EXPECT_FALSE(dec.FindField(2).valid());

  EXPECT_TRUE(dec.FindField(3).valid());
  EXPECT_EQ(dec.FindField(3).as_std_string(), "foobar");

  EXPECT_FALSE(dec.FindField(4).valid());

  EXPECT_TRUE(dec.FindField(6).valid());
  ProtoDecoder nest_dec(dec.FindField(6).as_bytes());
  EXPECT_FALSE(nest_dec.FindField(1).valid());
  EXPECT_TRUE(nest_dec.FindField(2).valid());
  EXPECT_EQ(nest_dec.FindField(2).as_int32(), -2000000000ll);
  EXPECT_TRUE(nest_dec.FindField(5).valid());
  EXPECT_EQ(nest_dec.FindField(5).as_bytes().size, 0u);
}

}  // namespace
}  // namespace protozero
