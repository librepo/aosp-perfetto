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
#include "src/protovm/test/utils.h"

namespace perfetto {
namespace protovm {
namespace test {

class RoCursorTest : public ::testing::Test {
 protected:
  void SetUp() override {
    cursor_empty_ = RoCursor{AsConstBytes(proto_empty_)};
    cursor_trace_entry_with_two_elements_ =
        RoCursor{AsConstBytes(proto_trace_entry_with_two_elements_)};
  }

  const std::string proto_empty_{};
  const std::string proto_trace_entry_with_two_elements_{
      SamplePackets::TraceEntryWithTwoElements().SerializeAsString()};

  RoCursor cursor_empty_;
  RoCursor cursor_trace_entry_with_two_elements_;
};

TEST_F(RoCursorTest, EnterField_IncompatibleWireType) {
  auto proto = SamplePackets::TraceEntryWithTwoElements().SerializeAsString();
  RoCursor cursor(AsConstBytes(proto));
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::kOk);
  ASSERT_EQ(cursor.EnterField(protos::Element::kIdFieldNumber), Status::kOk);
  // attempt enter operation on a scalar field
  ASSERT_EQ(cursor.EnterField(0), Status::kAbort);
}

TEST_F(RoCursorTest, EnterField_FieldNotAvailable) {
  {
    auto cursor = cursor_empty_;
    ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
              Status::kError);
  }
  {
    auto proto = SamplePackets::TraceEntryWithTwoElements().SerializeAsString();
    RoCursor cursor(AsConstBytes(proto));
    ASSERT_EQ(cursor.EnterField(0), Status::kError);
  }
}

TEST_F(RoCursorTest, EnterField_FieldAvailable) {
  auto cursor = cursor_trace_entry_with_two_elements_;
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::kOk);

  auto cursor_id = cursor;
  ASSERT_EQ(cursor_id.EnterField(protos::Element::kIdFieldNumber), Status::kOk);
  ASSERT_EQ(cursor_id.GetScalar(),
            std::make_tuple(Scalar::VarInt(0), Status::kOk));

  auto cursor_value = cursor;
  ASSERT_EQ(cursor_value.EnterField(protos::Element::kValueFieldNumber),
            Status::kOk);
  ASSERT_EQ(cursor_value.GetScalar(),
            std::make_tuple(Scalar::VarInt(10), Status::kOk));
}

TEST_F(RoCursorTest, EnterIndexedRepeatedField_IncompatibleWireType) {
  auto cursor = cursor_trace_entry_with_two_elements_;
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::kOk);
  ASSERT_EQ(cursor.EnterField(protos::Element::kIdFieldNumber), Status::kOk);
  // attempt enter operation on a scalar field
  ASSERT_EQ(cursor.EnterRepeatedFieldByIndex(0, 0), Status::kAbort);
}

TEST_F(RoCursorTest, EnterIndexedRepeatedField_FieldNotAvailable) {
  {
    auto cursor = cursor_empty_;
    ASSERT_EQ(cursor.EnterRepeatedFieldByIndex(
                  protos::TraceEntry::kElementsFieldNumber, 0),
              Status::kError);
  }
  {
    auto proto = SamplePackets::TraceEntryWithTwoElements().SerializeAsString();
    RoCursor cursor(AsConstBytes(proto));
    ASSERT_EQ(cursor.EnterRepeatedFieldByIndex(0, 0), Status::kError);
  }
}

TEST_F(RoCursorTest, EnterIndexedRepeatedField_FieldAvailable) {
  auto cursor_element0 = cursor_trace_entry_with_two_elements_;
  ASSERT_EQ(cursor_element0.EnterRepeatedFieldByIndex(
                protos::TraceEntry::kElementsFieldNumber, 0),
            Status::kOk);
  ASSERT_EQ(cursor_element0.EnterField(protos::Element::kIdFieldNumber),
            Status::kOk);
  ASSERT_EQ(cursor_element0.GetScalar(),
            std::make_tuple(Scalar::VarInt(0), Status::kOk));

  auto cursor_element1 = cursor_trace_entry_with_two_elements_;
  ASSERT_EQ(cursor_element1.EnterRepeatedFieldByIndex(
                protos::TraceEntry::kElementsFieldNumber, 1),
            Status::kOk);
  ASSERT_EQ(cursor_element1.EnterField(protos::Element::kIdFieldNumber),
            Status::kOk);
  ASSERT_EQ(cursor_element1.GetScalar(),
            std::make_tuple(Scalar::VarInt(1), Status::kOk));
}

TEST_F(RoCursorTest, IterateRepeatedField_IncompatibleWireType) {
  auto cursor = cursor_trace_entry_with_two_elements_;
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::kOk);
  ASSERT_EQ(cursor.EnterField(protos::Element::kIdFieldNumber), Status::kOk);
  // attempt to iterate scalar field
  auto [it, status] =
      cursor.IterateRepeatedField(protos::TraceEntry::kElementsFieldNumber);
  ASSERT_EQ(status, Status::kAbort);
}

TEST_F(RoCursorTest, IterateRepeatedField_FieldsNotAvailable) {
  {
    auto cursor = cursor_empty_;
    auto [it, status] =
        cursor.IterateRepeatedField(protos::TraceEntry::kElementsFieldNumber);
    ASSERT_EQ(status, Status::kOk);
    ASSERT_FALSE(it);
  }
  {
    auto proto = SamplePackets::TraceEntryWithTwoElements().SerializeAsString();
    RoCursor cursor(AsConstBytes(proto));
    auto [it, status] = cursor.IterateRepeatedField(0);
    ASSERT_EQ(status, Status::kOk);
    ASSERT_FALSE(it);
  }
}

TEST_F(RoCursorTest, IterateRepeatedField_FieldsAvailable) {
  auto cursor = cursor_trace_entry_with_two_elements_;
  auto [it, status] =
      cursor.IterateRepeatedField(protos::TraceEntry::kElementsFieldNumber);
  ASSERT_EQ(status, Status::kOk);
  // elements[0]
  {
    ASSERT_TRUE(it);
    auto cursor_element = *it;
    ASSERT_EQ(cursor_element.EnterField(protos::Element::kIdFieldNumber),
              Status::kOk);
    auto [value, status_value] = cursor_element.GetScalar();
    ASSERT_EQ(status_value, Status::kOk);
    ASSERT_EQ(value, Scalar::VarInt(0));
  }
  ++it;
  // elements[1]
  {
    ASSERT_TRUE(it);
    auto cursor_element = *it;
    ASSERT_EQ(cursor_element.EnterField(protos::Element::kIdFieldNumber),
              Status::kOk);
    auto [value, status_value] = cursor_element.GetScalar();
    ASSERT_EQ(status_value, Status::kOk);
    ASSERT_EQ(value, Scalar::VarInt(1));
  }
}

TEST_F(RoCursorTest, IsScalar) {
  protos::TraceEntry entry;
  auto* element = entry.add_elements();
  element->set_id(1);
  element->set_value(2);
  element->set_value_fixed32(3);
  element->set_value_fixed64(4);

  auto proto = entry.SerializeAsString();
  auto cursor = RoCursor{AsConstBytes(proto)};

  EXPECT_FALSE(cursor.IsScalar());

  cursor.EnterRepeatedFieldByIndex(protos::TraceEntry::kElementsFieldNumber, 0);
  EXPECT_FALSE(cursor.IsScalar());

  auto id = cursor;
  id.EnterField(protos::Element::kIdFieldNumber);
  EXPECT_TRUE(id.IsScalar());

  auto value = cursor;
  value.EnterField(protos::Element::kValueFieldNumber);
  EXPECT_TRUE(value.IsScalar());

  auto value32 = cursor;
  value32.EnterField(protos::Element::kValueFixed32FieldNumber);
  EXPECT_TRUE(value32.IsScalar());

  auto value64 = cursor;
  value64.EnterField(protos::Element::kValueFixed64FieldNumber);
  EXPECT_TRUE(value64.IsScalar());
}

TEST_F(RoCursorTest, IsBytes) {
  auto cursor = cursor_trace_entry_with_two_elements_;
  EXPECT_TRUE(cursor.IsBytes());

  cursor.EnterRepeatedFieldByIndex(protos::TraceEntry::kElementsFieldNumber, 0);
  EXPECT_TRUE(cursor.IsBytes());

  cursor.EnterField(protos::Element::kIdFieldNumber);
  EXPECT_FALSE(cursor.IsBytes());
}

TEST_F(RoCursorTest, GetScalar_IncompatibleWireType) {
  {
    auto cursor = cursor_empty_;
    ASSERT_EQ(cursor.GetScalar(), std::make_tuple(Scalar{}, Status::kAbort));
  }
  {
    auto cursor = cursor_trace_entry_with_two_elements_;
    ASSERT_EQ(cursor.GetScalar(), std::make_tuple(Scalar{}, Status::kAbort));
    ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
              Status::kOk);
    ASSERT_EQ(cursor.GetScalar(), std::make_tuple(Scalar{}, Status::kAbort));
  }
}

TEST_F(RoCursorTest, GetScalar_Success) {
  auto cursor = cursor_trace_entry_with_two_elements_;
  cursor.EnterField(protos::TraceEntry::kElementsFieldNumber);

  auto id = cursor;
  id.EnterField(protos::Element::kIdFieldNumber);
  ASSERT_EQ(id.GetScalar(), std::make_tuple(Scalar::VarInt(0), Status::kOk));

  auto value = cursor;
  value.EnterField(protos::Element::kValueFieldNumber);
  ASSERT_EQ(value.GetScalar(),
            std::make_tuple(Scalar::VarInt(10), Status::kOk));

  auto value_fixed32 = cursor;
  value_fixed32.EnterField(protos::Element::kValueFixed32FieldNumber);
  ASSERT_EQ(value_fixed32.GetScalar(),
            std::make_tuple(Scalar::Fixed32(32), Status::kOk));

  auto value_fixed64 = cursor;
  value_fixed64.EnterField(protos::Element::kValueFixed64FieldNumber);
  ASSERT_EQ(value_fixed64.GetScalar(),
            std::make_tuple(Scalar::Fixed64(64), Status::kOk));
}

TEST_F(RoCursorTest, GetBytes_IncompatibleWireType) {
  auto cursor = cursor_trace_entry_with_two_elements_;
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::kOk);
  ASSERT_EQ(cursor.EnterField(protos::Element::kValueFieldNumber), Status::kOk);

  auto [bytes, status] = cursor.GetBytes();
  ASSERT_EQ(status, Status::kAbort);
}

TEST_F(RoCursorTest, GetBytes_Success) {
  auto cursor = cursor_trace_entry_with_two_elements_;

  // full trace entry
  {
    auto [bytes, status] = cursor.GetBytes();
    ASSERT_EQ(status, Status::kOk);

    protos::TraceEntry entry;
    entry.ParseFromString(bytes.ToStdString());

    ASSERT_EQ(entry.elements_size(), 2);
    ASSERT_EQ(entry.elements(0).id(), 0);
    ASSERT_EQ(entry.elements(0).value(), 10);
    ASSERT_EQ(entry.elements(1).id(), 1);
    ASSERT_EQ(entry.elements(1).value(), 11);
  }

  // elements[0]
  {
    ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
              Status::kOk);

    auto [bytes, status] = cursor.GetBytes();
    ASSERT_EQ(status, Status::kOk);

    protos::Element element;
    element.ParseFromString(bytes.ToStdString());

    ASSERT_EQ(element.id(), 0);
    ASSERT_EQ(element.value(), 10);
  }
}

}  // namespace test
}  // namespace protovm
}  // namespace perfetto
