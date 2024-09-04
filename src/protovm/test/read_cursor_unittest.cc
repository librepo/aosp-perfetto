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
#include <string>
#include <tuple>

#include "perfetto/protozero/field.h"
#include "test/gtest_and_gmock.h"

#include "src/protovm/read_cursor.h"
#include "src/protovm/status.h"
#include "src/protovm/test/protos/incremental_trace.pb.h"

namespace perfetto {
namespace protovm {
namespace test {

class ReadCursorTest : public ::testing::Test {
 protected:
  void SetUp() override {
    protos::TraceEntry entry;
    {
      auto* element = entry.add_elements();
      element->set_id(0);
      element->set_value(10);
    }
    {
      auto* element = entry.add_elements();
      element->set_id(1);
      element->set_value(11);
    }
    data_buffer_ = entry.SerializeAsString();
    data_ = protozero::ConstBytes{
        reinterpret_cast<std::uint8_t*>(data_buffer_.data()),
        data_buffer_.size()};
  }

  protozero::ConstBytes data_empty_{nullptr, 0};

  std::string data_buffer_;
  protozero::ConstBytes data_;
};

TEST_F(ReadCursorTest, InvalidRequestedField) {
  protozero::ConstBytes no_data{nullptr, 0};
  ReadCursor cursor(no_data);

  ASSERT_EQ(cursor.EnterRepeatedField(10, 11), Status::ERROR);
  ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(0, Status::ABORT));
}

TEST_F(ReadCursorTest, EnterField_field_not_available) {
  {
    ReadCursor cursor(data_empty_);
    ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
              Status::ERROR);
  }
  {
    ReadCursor cursor(data_);
    ASSERT_EQ(cursor.EnterField(0), Status::ERROR);
  }
}

TEST_F(ReadCursorTest, EnterField_incompatible_wire_type) {
  ReadCursor cursor(data_);
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::OK);
  ASSERT_EQ(cursor.EnterField(protos::Element::kIdFieldNumber), Status::OK);
  // attempt enter operation on a Varint field
  ASSERT_EQ(cursor.EnterField(0), Status::ABORT);
}

TEST_F(ReadCursorTest, EnterField_success) {
  ReadCursor cursor(data_);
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
    ReadCursor cursor(data_empty_);
    ASSERT_EQ(
        cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0),
        Status::ERROR);
  }
  {
    ReadCursor cursor(data_);
    ASSERT_EQ(cursor.EnterRepeatedField(0, 0), Status::ERROR);
  }
}

TEST_F(ReadCursorTest, EnterRepeatedField_incompatible_wire_type) {
  ReadCursor cursor(data_);
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::OK);
  ASSERT_EQ(cursor.EnterField(protos::Element::kIdFieldNumber), Status::OK);
  // attempt enter operation on a VarInt field
  ASSERT_EQ(cursor.EnterRepeatedField(0, 0), Status::ABORT);
}

TEST_F(ReadCursorTest, EnterRepeatedField_success) {
  ReadCursor cursor_element0(data_);
  ASSERT_EQ(cursor_element0.EnterRepeatedField(
                protos::TraceEntry::kElementsFieldNumber, 0),
            Status::OK);
  ASSERT_EQ(cursor_element0.EnterField(protos::Element::kIdFieldNumber),
            Status::OK);
  ASSERT_EQ(cursor_element0.GetVarIntValue(), std::make_tuple(0, Status::OK));

  ReadCursor cursor_element1(data_);
  ASSERT_EQ(cursor_element1.EnterRepeatedField(
                protos::TraceEntry::kElementsFieldNumber, 1),
            Status::OK);
  ASSERT_EQ(cursor_element1.EnterField(protos::Element::kIdFieldNumber),
            Status::OK);
  ASSERT_EQ(cursor_element1.GetVarIntValue(), std::make_tuple(1, Status::OK));
}

TEST_F(ReadCursorTest, GetVarIntValue_incompatible_wire_type) {
  {
    ReadCursor cursor(data_empty_);
    ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(0, Status::ABORT));
  }
  {
    ReadCursor cursor(data_);
    ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(0, Status::ABORT));
    ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
              Status::OK);
    ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(0, Status::ABORT));
  }
}

TEST_F(ReadCursorTest, GetVarIntValue_success) {
  ReadCursor cursor(data_);
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::OK);
  ASSERT_EQ(cursor.EnterField(protos::Element::kValueFieldNumber), Status::OK);
  ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(10, Status::OK));
}

}  // namespace test
}  // namespace protovm
}  // namespace perfetto
