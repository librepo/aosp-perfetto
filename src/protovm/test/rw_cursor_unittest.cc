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
#include "src/protovm/test/utils.h"
#include "test/gtest_and_gmock.h"

#include "src/protovm/rw_proto.h"
#include "src/protovm/status.h"
#include "src/protovm/test/protos/incremental_trace.pb.h"
#include "src/protovm/test/sample_packets.h"
#include "src/protovm/test/utils.h"

namespace perfetto {
namespace protovm {
namespace test {

class RwCursorTest : public ::testing::Test {
 protected:
  void SetUp() override { PopulateRwProtoWithTwoElements(); }

  void PopulateRwProtoWithTwoElements() {
    auto root = data_trace_entry_with_two_elements_.Root();

    // elements[0]
    {
      auto element = root;
      element.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0);
      // id field
      {
        auto id = element;
        id.EnterField(protos::Element::kIdFieldNumber);
        id.SetVarInt(0);
      }
      // value field
      {
        auto value = element;
        value.EnterField(protos::Element::kValueFieldNumber);
        value.SetVarInt(10);
      }
    }

    // elements[1]
    {
      auto element = root;
      element.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 1);
      // id field
      {
        auto id = element;
        id.EnterField(protos::Element::kIdFieldNumber);
        id.SetVarInt(1);
      }
      // value field
      {
        auto value = element;
        value.EnterField(protos::Element::kValueFieldNumber);
        value.SetVarInt(11);
      }
    }
  }

  void CheckProtoWithTwoElements(const std::string& proto) const {
    protos::TraceEntry entry;
    entry.ParseFromString(proto);

    ASSERT_EQ(entry.elements_size(), 2);

    ASSERT_EQ(entry.elements(0).id(), 0);
    ASSERT_EQ(entry.elements(0).value(), 10);

    ASSERT_EQ(entry.elements(1).id(), 1);
    ASSERT_EQ(entry.elements(1).value(), 11);
  }

  std::shared_ptr<RwProto::AllocatorType> allocator_ =
      std::make_shared<RwProto::AllocatorType>(1000000, 1000000);
  RwProto data_empty_{allocator_};
  RwProto data_trace_entry_with_two_elements_{allocator_};
};

TEST_F(RwCursorTest, HasField_IncompatibleWireType) {
  // TODO: refactoring needed
  RwProto::Cursor cursor = data_trace_entry_with_two_elements_.Root();
  cursor.EnterField(protos::TraceEntry::kElementsFieldNumber);
  cursor.EnterField(protos::Element::kIdFieldNumber);
  // ASSERT_EQ(cursor.HasField(0), Status::kAbort); //TODO: add Status return
  // value, sa it is a logic error checking that a leaf (e.g. VarInt) has a
  // subfield
}

TEST_F(RwCursorTest, HasField_FieldNotAvailable) {
  {
    RwProto::Cursor cursor = data_empty_.Root();
    ASSERT_EQ(cursor.HasField(protos::TraceEntry::kElementsFieldNumber),
              std::make_tuple(false, Status::kOk));
  }
  {
    RwProto::Cursor cursor = data_trace_entry_with_two_elements_.Root();
    ASSERT_EQ(cursor.HasField(0), std::make_tuple(false, Status::kOk));
  }
  {
    RwProto::Cursor cursor = data_trace_entry_with_two_elements_.Root();
    cursor.EnterField(protos::TraceEntry::kElementsFieldNumber);
    ASSERT_EQ(cursor.HasField(0), std::make_tuple(false, Status::kOk));
  }
}

TEST_F(RwCursorTest, HasField_FieldAvailable) {
  {
    RwProto::Cursor cursor = data_trace_entry_with_two_elements_.Root();
    ASSERT_EQ(cursor.HasField(protos::TraceEntry::kElementsFieldNumber),
              std::make_tuple(true, Status::kOk));
  }
  {
    RwProto::Cursor cursor = data_trace_entry_with_two_elements_.Root();
    cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0);
    ASSERT_EQ(cursor.HasField(protos::Element::kIdFieldNumber),
              std::make_tuple(true, Status::kOk));
    ASSERT_EQ(cursor.HasField(protos::Element::kValueFieldNumber),
              std::make_tuple(true, Status::kOk));
  }
}

TEST_F(RwCursorTest, HasField_FieldNotAvailableAsBytes) {
  RwProto::Cursor cursor = data_empty_.Root();
  auto proto = SamplePackets::TraceEntryWithTwoElements().SerializeAsString();
  cursor.SetBytes(AsConstBytes(proto));
  ASSERT_EQ(cursor.HasField(0), std::make_tuple(false, Status::kOk));
}

TEST_F(RwCursorTest, HasField_FieldAvailableAsBytes) {
  RwProto::Cursor cursor = data_empty_.Root();
  auto proto = SamplePackets::TraceEntryWithTwoElements().SerializeAsString();
  cursor.SetBytes(AsConstBytes(proto));
  ASSERT_EQ(cursor.HasField(protos::TraceEntry::kElementsFieldNumber),
            std::make_tuple(true, Status::kOk));
  cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0);
  ASSERT_EQ(cursor.HasField(protos::Element::kIdFieldNumber),
            std::make_tuple(true, Status::kOk));
  ASSERT_EQ(cursor.HasField(protos::Element::kValueFieldNumber),
            std::make_tuple(true, Status::kOk));
}

TEST_F(RwCursorTest, EnterField_IncompatibleWireType) {
  auto cursor = data_trace_entry_with_two_elements_.Root();
  ASSERT_EQ(
      cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0),
      Status::kOk);
  ASSERT_EQ(cursor.EnterField(protos::Element::kIdFieldNumber), Status::kOk);
  ASSERT_EQ(cursor.EnterField(0), Status::kAbort);
}

TEST_F(RwCursorTest, EnterField_FieldNotAvailableGetsCreated) {
  RwProto::Cursor cursor = data_empty_.Root();
  ASSERT_EQ(cursor.EnterField(protos::TraceEntry::kElementsFieldNumber),
            Status::kOk);
  ASSERT_EQ(cursor.EnterField(protos::Element::kIdFieldNumber), Status::kOk);
  cursor.SetVarInt(10);

  protos::TraceEntry entry;
  entry.ParseFromString(data_empty_.SerializeAsString());
  ASSERT_EQ(entry.elements_size(), 1);
  ASSERT_EQ(entry.elements(0).id(), 10);
}

TEST_F(RwCursorTest, EnterField_FieldAvailable) {
  RwProto::Cursor cursor = data_trace_entry_with_two_elements_.Root();
  ASSERT_EQ(
      cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0),
      Status::kOk);
  ASSERT_EQ(cursor.EnterField(protos::Element::kIdFieldNumber), Status::kOk);

  CheckProtoWithTwoElements(
      data_trace_entry_with_two_elements_.SerializeAsString());
}

// TODO: uncomment as soon as repeated fields are properly handled
//  TEST_F(RwCursorTest, EnterField_FieldNotAvailableAsBytesGetsCreated) {
//    RwProto::Cursor cursor = data_empty_.Root();
//    auto packet = SamplePackets::TraceEntryWithTwoElements();
//    //packet.mutable_elements(0)->clear_value();
//    auto proto = packet.SerializeAsString();
//
//    cursor.SetBytes(AsConstBytes(proto));
//    //TODO
//
//    CheckProtoWithTwoElements(data_empty_.SerializeAsString());
//  }

TEST_F(RwCursorTest, EnterField_FieldAvailableAsBytes) {
  auto cursor = data_empty_.Root();
  auto proto = SamplePackets::TraceEntryWithTwoElements().SerializeAsString();
  cursor.SetBytes(AsConstBytes(proto));

  ASSERT_EQ(
      cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0),
      Status::kOk);
  ASSERT_EQ(cursor.EnterField(protos::Element::kIdFieldNumber), Status::kOk);
  ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(0, Status::kOk));
}

TEST_F(RwCursorTest, EnterRepeatedField_IncompatibleWireType) {
  auto cursor = data_trace_entry_with_two_elements_.Root();
  cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0);
  cursor.EnterField(protos::Element::kIdFieldNumber);
  ASSERT_EQ(cursor.EnterRepeatedField(0, 0), Status::kAbort);
}

// Insert new element if index == elements_size() + 1 (append operation)
TEST_F(RwCursorTest, EnterRepeatedField_FieldNotAvailable_Append) {
  auto cursor = data_empty_.Root();

  // elements[0].value = 100
  {
    auto element0 = cursor;
    ASSERT_EQ(element0.EnterRepeatedField(
                  protos::TraceEntry::kElementsFieldNumber, 0),
              Status::kOk);
    element0.EnterField(protos::Element::kValueFieldNumber);
    element0.SetVarInt(100);
  }

  // elements[1].value = 101
  {
    auto element1 = cursor;
    ASSERT_EQ(element1.EnterRepeatedField(
                  protos::TraceEntry::kElementsFieldNumber, 1),
              Status::kOk);
    element1.EnterField(protos::Element::kValueFieldNumber);
    element1.SetVarInt(101);
  }

  auto proto = data_empty_.SerializeAsString();
  protos::TraceEntry entry;
  entry.ParseFromString(proto);
  ASSERT_EQ(entry.elements_size(), 2);
  ASSERT_EQ(entry.elements(0).value(), 100);
  ASSERT_EQ(entry.elements(1).value(), 101);
}

// Abort if index > elements_size() + 1
// (currently only append semantic is supported)
TEST_F(RwCursorTest, EnterRepeatedField_FieldNotAvailable_Abort) {
  {
    auto cursor = data_empty_.Root();
    ASSERT_EQ(
        cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 1),
        Status::kAbort);
  }
  {
    auto cursor = data_trace_entry_with_two_elements_.Root();
    ASSERT_EQ(
        cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 3),
        Status::kAbort);
  }
}

TEST_F(RwCursorTest, EnterRepeatedField_FieldAvailable) {
  auto cursor = data_trace_entry_with_two_elements_.Root();

  // elements[0].id = 100
  {
    auto id = cursor;
    ASSERT_EQ(
        id.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0),
        Status::kOk);
    id.EnterField(protos::Element::kIdFieldNumber);
    id.SetVarInt(100);
  }

  // elements[1].id = 101
  {
    auto id = cursor;
    ASSERT_EQ(
        id.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 1),
        Status::kOk);
    id.EnterField(protos::Element::kIdFieldNumber);
    id.SetVarInt(101);
  }

  auto proto = data_trace_entry_with_two_elements_.SerializeAsString();
  protos::TraceEntry entry;
  entry.ParseFromString(proto);
  ASSERT_EQ(entry.elements_size(), 2);
  ASSERT_EQ(entry.elements(0).id(), 100);
  ASSERT_EQ(entry.elements(0).value(), 10);
  ASSERT_EQ(entry.elements(1).id(), 101);
  ASSERT_EQ(entry.elements(1).value(), 11);
}

TEST_F(RwCursorTest, EnterMappedRepeatedField_IncompatibleWireType) {
  // TODO
}

TEST_F(RwCursorTest, EnterMappedRepeatedField_FieldNotAvailable) {
  // TODO
}

TEST_F(RwCursorTest, EnterMappedRepeatedField_Success) {
  // TODO
}

TEST_F(RwCursorTest, IterateRepeatedField_IncompatibleWireType) {
  // TODO
}

TEST_F(RwCursorTest, IterateRepeatedField_FieldsNotAvailable) {
  // TODO
}

TEST_F(RwCursorTest, IterateRepeatedField_FieldsAvailable) {
  // TODO
}

TEST_F(RwCursorTest, GetVarIntValue_IncompatibleWireType) {
  auto cursor = data_trace_entry_with_two_elements_.Root();
  ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(0, Status::kAbort));

  cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0);
  ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(0, Status::kAbort));

  cursor.EnterField(1000);
  ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(0, Status::kAbort));
}

TEST_F(RwCursorTest, GetVarIntValue_Success) {
  auto cursor = data_trace_entry_with_two_elements_.Root();
  cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0);
  cursor.EnterField(protos::Element::kValueFieldNumber);
  ASSERT_EQ(cursor.GetVarIntValue(), std::make_tuple(10, Status::kOk));
}

TEST_F(RwCursorTest, SetBytes_IncompatibleWireType) {
  auto cursor = data_trace_entry_with_two_elements_.Root();
  cursor.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0);
  cursor.EnterField(protos::Element::kIdFieldNumber);

  // bytes represent a message, hence replacing a VarInt with bytes means we are
  // changing the proto schema which is a logic error
  ASSERT_EQ(cursor.SetBytes(protozero::ConstBytes{}), Status::kAbort);
}

TEST_F(RwCursorTest, SetBytes_InitializesEmptyField) {
  auto cursor = data_empty_.Root();
  auto proto = SamplePackets{}.TraceEntryWithTwoElements().SerializeAsString();
  ASSERT_EQ(cursor.SetBytes(AsConstBytes(proto)), Status::kOk);

  // TODO: as soon as repeated fields are supported
  // CheckProtoWithTwoElements(data_empty_.SerializeAsString());
}

TEST_F(RwCursorTest, SetBytes_UpdatesExistingField) {
  auto root = data_empty_.Root();

  // elements[0]
  {
    auto element = root;
    element.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 0);

    // id field
    {
      auto id = element;
      id.EnterField(protos::Element::kIdFieldNumber);
      id.SetVarInt(0xdeadbeef);
    }

    // overwrite existing id field
    auto proto = SamplePackets::TraceEntryWithTwoElements()
                     .elements(0)
                     .SerializeAsString();
    element.SetBytes(AsConstBytes(proto));
  }

  // elements[1]
  {
    auto element = root;
    element.EnterRepeatedField(protos::TraceEntry::kElementsFieldNumber, 1);

    // value field
    {
      auto value = element;
      value.EnterField(protos::Element::kValueFieldNumber);
      value.SetVarInt(0xdeadbeef);
    }

    // overwrite existing id field
    auto proto = SamplePackets::TraceEntryWithTwoElements()
                     .elements(1)
                     .SerializeAsString();
    element.SetBytes(AsConstBytes(proto));
  }

  CheckProtoWithTwoElements(data_empty_.SerializeAsString());
}

TEST_F(RwCursorTest, SerializeAsString) {
  CheckProtoWithTwoElements(
      data_trace_entry_with_two_elements_.SerializeAsString());
}

TEST_F(RwCursorTest, MemoryManagement) {
  // TODO:
  //  - allocates bytes
  //  - deallocates decomposed bytes
  //  - allocates new nodes
  //  - deallocates nodes replaced by bytes
}

TEST_F(RwCursorTest, OutOfMemory) {
  // TODO
}

}  // namespace test
}  // namespace protovm
}  // namespace perfetto
