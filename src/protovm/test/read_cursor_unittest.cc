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

#include "src/protovm/read_cursor.h"
#include "perfetto/protozero/field.h"
#include "src/protovm/test/protos/incremental_trace.pb.h"
#include "test/gtest_and_gmock.h"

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

  protozero::ConstBytes no_data_{nullptr, 0};

  std::string data_buffer_;
  protozero::ConstBytes data_;
};

TEST_F(ReadCursorTest, InvalidRequestedField) {
  protozero::ConstBytes no_data{nullptr, 0};
  ReadCursor cursor(no_data);

  ASSERT_EQ(cursor.EnterField(10), false);
  ASSERT_EQ(cursor.EnterRepeatedField(10, 11), false);
  ASSERT_EQ(cursor.GetVarIntValue(), std::nullopt);
}

TEST_F(ReadCursorTest, EnterField_no_data) {
  ReadCursor cursor(no_data_);
  ASSERT_EQ(cursor.EnterField(10), false);
}

// TODO:
//  EnterField_no_field
//  EnterField_not_length_delimited_wire_type
//  Same for EnterRepeatedField + GetVarIntValue

TEST_F(ReadCursorTest, EnterField_success) {
  ReadCursor cursor(data_);
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber), true);

  auto cursor_id = cursor;
  ASSERT_EQ(cursor_id.EnterField(protos::Element::kIdFieldNumber), true);
  ASSERT_EQ(cursor_id.GetVarIntValue(), 0);

  auto cursor_value = cursor;
  ASSERT_EQ(cursor_value.EnterField(protos::Element::kValueFieldNumber), true);
  ASSERT_EQ(cursor_value.GetVarIntValue(), 10);
}

TEST_F(ReadCursorTest, EnterRepeatedField_success) {
  ReadCursor cursor_element0(data_);
  ASSERT_EQ(cursor_element0.EnterRepeatedField(
                protos::TraceEntry::kElementsFieldNumber, 0),
            true);
  ASSERT_EQ(cursor_element0.EnterField(protos::Element::kIdFieldNumber), true);
  ASSERT_EQ(cursor_element0.GetVarIntValue(), 0);

  ReadCursor cursor_element1(data_);
  ASSERT_EQ(cursor_element1.EnterRepeatedField(
                protos::TraceEntry::kElementsFieldNumber, 1),
            true);
  ASSERT_EQ(cursor_element1.EnterField(protos::Element::kIdFieldNumber), true);
  ASSERT_EQ(cursor_element1.GetVarIntValue(), 1);
}

TEST_F(ReadCursorTest, GetVarIntValue_success) {
  ReadCursor cursor(data_);
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber), true);
  ASSERT_EQ(cursor.EnterField(protos::Element::kValueFieldNumber), true);
  ASSERT_EQ(cursor.GetVarIntValue(), 10);
}

TEST_F(ReadCursorTest, GetVarIntValue_not_VarInt_wire_type) {
  ReadCursor cursor(data_);
  ASSERT_EQ(cursor.GetVarIntValue(), std::nullopt);
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber), true);
  ASSERT_EQ(cursor.GetVarIntValue(), std::nullopt);
  ASSERT_EQ(cursor.EnterField(protos::Element::kValueFieldNumber), true);
  ASSERT_EQ(cursor.GetVarIntValue(), 10);
}

}  // namespace test
}  // namespace protovm
}  // namespace perfetto
