/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include <cstdint>
#include <tuple>

#include "perfetto/protozero/field.h"
#include "test/gtest_and_gmock.h"

#include "src/protovm/ro_cursor.h"
#include "src/protovm/status.h"
#include "src/protovm/test/protos/incremental_trace.pb.h"
#include "src/protovm/test/sample_packets.h"

namespace perfetto {
namespace protovm {
namespace test {

class ReadCursorTest : public ::testing::Test {
 protected:
  protozero::ConstBytes data_empty_{nullptr, 0};
};

TEST_F(ReadCursorTest, EnterField_field_not_available) {
  {
    RoCursor cursor(data_empty_);
    ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
              Status::ERROR);
  }
  {
    RoCursor cursor(SamplePackets().TraceEntryWithTwoElements());
    ASSERT_EQ(cursor.EnterField(0), Status::ERROR);
  }
}

TEST_F(ReadCursorTest, EnterField_incompatible_wire_type) {
  RoCursor cursor(SamplePackets().TraceEntryWithTwoElements());
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::OK);
  ASSERT_EQ(cursor.EnterField(protos::Element::kIdFieldNumber), Status::OK);
  // attempt enter operation on a Varint field
  ASSERT_EQ(cursor.EnterField(0), Status::ABORT);
}

TEST_F(ReadCursorTest, EnterField_success) {
  RoCursor cursor(SamplePackets().TraceEntryWithTwoElements());
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::OK);

  auto cursor_id = cursor;
  ASSERT_EQ(cursor_id.EnterField(protos::Element::kIdFieldNumber), Status::OK);
  ASSERT_EQ(cursor_id.GetVarIntValue(), std::make_tuple(0, Status::OK));

  auto cursor_value = cursor;
  ASSERT_EQ(cursor_value.EnterField(protos::Element::kValueFieldNumber),
            Status::OK);
  ASSERT_EQ(cursor_value.GetVarIntValue(), std::make_tuple(10, Status::OK));
}

TEST_F(ReadCursorTest, EnterRepeatedField_field_not_available) {
  {
    RoCursor cursor(data_empty_);
    ASSERT_EQ(
        cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0),
        Status::ERROR);
  }
  {
    RoCursor cursor(SamplePackets().TraceEntryWithTwoElements());
    ASSERT_EQ(cursor.EnterRepeatedField(0, 0), Status::ERROR);
  }
}

TEST_F(ReadCursorTest, EnterRepeatedField_incompatible_wire_type) {
  RoCursor cursor(SamplePackets().TraceEntryWithTwoElements());
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::OK);
  ASSERT_EQ(cursor.EnterField(protos::Element::kIdFieldNumber), Status::OK);
  // attempt enter operation on a VarInt field
  ASSERT_EQ(cursor.EnterRepeatedField(0, 0), Status::ABORT);
}

TEST_F(ReadCursorTest, EnterRepeatedField_success) {
  RoCursor cursor_element0(SamplePackets().TraceEntryWithTwoElements());
  ASSERT_EQ(cursor_element0.EnterRepeatedField(
                protos::TraceEntry::kElementsFieldNumber, 0),
            Status::OK);
  ASSERT_EQ(cursor_element0.EnterField(protos::Element::kIdFieldNumber),
            Status::OK);
  ASSERT_EQ(cursor_element0.GetVarIntValue(), std::make_tuple(0, Status::OK));

  RoCursor cursor_element1(SamplePackets().TraceEntryWithTwoElements());
  ASSERT_EQ(cursor_element1.EnterRepeatedField(
                protos::TraceEntry::kElementsFieldNumber, 1),
            Status::OK);
  ASSERT_EQ(cursor_element1.EnterField(protos::Element::kIdFieldNumber),
            Status::OK);
  ASSERT_EQ(cursor_element1.GetVarIntValue(), std::make_tuple(1, Status::OK));
}

TEST_F(ReadCursorTest, GetVarIntValue_incompatible_wire_type) {
  {
    RoCursor cursor(data_empty_);
    ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(0, Status::ABORT));
  }
  {
    RoCursor cursor(SamplePackets().TraceEntryWithTwoElements());
    ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(0, Status::ABORT));
    ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
              Status::OK);
    ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(0, Status::ABORT));
  }
}

TEST_F(ReadCursorTest, GetVarIntValue_success) {
  RoCursor cursor(SamplePackets().TraceEntryWithTwoElements());
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::OK);
  ASSERT_EQ(cursor.EnterField(protos::Element::kValueFieldNumber), Status::OK);
  ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(10, Status::OK));
}

TEST_F(ReadCursorTest, IterateRepeatedField_incompatible_wire_type) {
  RoCursor cursor(SamplePackets().TraceEntryWithTwoElements());
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::OK);
  ASSERT_EQ(cursor.EnterField(protos::Element::kIdFieldNumber), Status::OK);
  // attempt to iterate VarInt field
  auto [it, status] =
      cursor.IterateRepeatedField(protos::TraceEntry::kElementsFieldNumber);
  ASSERT_EQ(status, Status::ABORT);
}

TEST_F(ReadCursorTest, IterateRepeatedField_no_fields_to_iterate) {
  {
    RoCursor cursor(data_empty_);
    auto [it, status] =
        cursor.IterateRepeatedField(protos::TraceEntry::kElementsFieldNumber);
    ASSERT_EQ(status, Status::OK);
    ASSERT_FALSE(it);
  }
  {
    RoCursor cursor(SamplePackets().TraceEntryWithTwoElements());
    auto [it, status] = cursor.IterateRepeatedField(0);
    ASSERT_EQ(status, Status::OK);
    ASSERT_FALSE(it);
  }
}

TEST_F(ReadCursorTest, IterateRepeatedField_N_fields_to_iterate) {
  RoCursor cursor(SamplePackets().TraceEntryWithTwoElements());
  auto [it, status] =
      cursor.IterateRepeatedField(protos::TraceEntry::kElementsFieldNumber);
  ASSERT_EQ(status, Status::OK);
  // elements[0]
  {
    ASSERT_TRUE(it);
    auto cursor_element = *it;
    ASSERT_EQ(cursor_element.EnterField(protos::Element::kIdFieldNumber),
              Status::OK);
    auto [value, status_value] = cursor_element.GetVarIntValue();
    ASSERT_EQ(status_value, Status::OK);
    ASSERT_EQ(value, static_cast<uint64_t>(0));
  }
  ++it;
  // elements[1]
  {
    ASSERT_TRUE(it);
    auto cursor_element = *it;
    ASSERT_EQ(cursor_element.EnterField(protos::Element::kIdFieldNumber),
              Status::OK);
    auto [value, status_value] = cursor_element.GetVarIntValue();
    ASSERT_EQ(status_value, Status::OK);
    ASSERT_EQ(value, static_cast<uint64_t>(1));
  }
}

}  // namespace test
}  // namespace protovm
}  // namespace perfetto
