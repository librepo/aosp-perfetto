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

#include "perfetto/protozero/field.h"
#include "src/protovm/test/sample_packets.h"
#include "test/gtest_and_gmock.h"

#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "src/protovm/test/protos/incremental_trace.pb.h"
#include "src/protovm/test/sample_instructions.h"
#include "src/protovm/test/utils.h"
#include "src/protovm/vm.h"

namespace perfetto {
namespace protovm {
namespace test {

class VmTest : public ::testing::Test {
 protected:
  SampleInstructions sample_instructions;
};

TEST_F(VmTest, NoPacket) {
  // TODO
}

TEST_F(VmTest, SingleInitialPatch) {
  // TODO
}

TEST_F(VmTest, PatchIncrementalStateWithDelOperation) {
  Vm vm{sample_instructions.IncrementalTraceInstructions()};

  auto patch = SamplePackets::PatchWithInitialState().SerializeAsString();
  vm.ApplyPatch(AsConstBytes(patch));

  patch = SamplePackets::PatchWithDelOperation().SerializeAsString();
  vm.ApplyPatch(AsConstBytes(patch));

  protos::TraceEntry state{};
  state.ParseFromString(vm.SerializeIncrementalState());
  ASSERT_EQ(state.elements_size(), 1);
  ASSERT_EQ(state.elements(0).id(), 1);
  ASSERT_EQ(state.elements(0).value(), 10);
}

TEST_F(VmTest, PatchIncrementalStateWithMergeOperation) {
  Vm vm{sample_instructions.IncrementalTraceInstructions()};

  // TODO: remove initial state and have "merge operation 1" (only one field of
  // elements[0]) + "merge operation 2" (all fields of elements[0..1]) packets
  auto patch = SamplePackets::PatchWithInitialState().SerializeAsString();
  vm.ApplyPatch(AsConstBytes(patch));

  patch = SamplePackets::PatchWithMergeOperation().SerializeAsString();
  vm.ApplyPatch(AsConstBytes(patch));

  protos::TraceEntry state{};
  state.ParseFromString(vm.SerializeIncrementalState());
  ASSERT_EQ(state.elements_size(), 2);
  ASSERT_EQ(state.elements(0).id(), 0);
  ASSERT_EQ(state.elements(0).value(), 100);
  ASSERT_EQ(state.elements(1).id(), 1);
  ASSERT_EQ(state.elements(1).value(), 101);
}

TEST_F(VmTest, PatchIncrementalStateWithSetOperation) {
  Vm vm{sample_instructions.IncrementalTraceInstructions()};

  {
    protos::TraceEntry state{};
    state.ParseFromString(vm.SerializeIncrementalState());
    ASSERT_EQ(state.elements_size(), 0);
  }

  auto patch = SamplePackets::PatchWithInitialState().SerializeAsString();
  vm.ApplyPatch(AsConstBytes(patch));

  {
    protos::TraceEntry state{};
    state.ParseFromString(vm.SerializeIncrementalState());
    ASSERT_EQ(state.elements_size(), 2);
    ASSERT_EQ(state.elements(0).id(), 0);
    ASSERT_EQ(state.elements(0).value(), 10);
    ASSERT_EQ(state.elements(1).id(), 1);
    ASSERT_EQ(state.elements(1).value(), 11);
  }

  patch = SamplePackets::PatchWithSetOperation().SerializeAsString();
  vm.ApplyPatch(AsConstBytes(patch));

  {
    protos::TraceEntry state{};
    state.ParseFromString(vm.SerializeIncrementalState());
    ASSERT_EQ(state.elements_size(), 2);
    ASSERT_EQ(state.elements(0).id(), 0);
    ASSERT_FALSE(state.elements(0).has_value());
    ASSERT_EQ(state.elements(1).id(), 1);
    ASSERT_EQ(state.elements(1).value(), 101);
  }
}

// TODO: remove all tests below

TEST_F(VmTest, Experiment_CanSplitBlobs) {
  perfetto::protovm::test::protos::TraceEntry entry;
  auto* element = entry.add_elements();
  element->set_id(10);
  element->set_value(10);
  element = entry.add_elements();
  element->set_id(11);
  element->set_value(11);

  auto blob = entry.SerializeAsString();

  // Split
  protozero::ProtoDecoder decoder(blob.data(), blob.size());

  auto prev_offset = decoder.read_offset();
  auto field0 = decoder.ReadField();
  ASSERT_TRUE(field0.valid());
  ASSERT_EQ(field0.id(), 1ul);
  auto blobElement0 = std::string_view(blob.data() + prev_offset,
                                       decoder.read_offset() - prev_offset);

  prev_offset = decoder.read_offset();
  auto field1 = decoder.ReadField();
  ASSERT_TRUE(field1.valid());
  ASSERT_EQ(field1.id(), 1ul);
  auto blobElement1 = std::string_view(blob.data() + prev_offset,
                                       decoder.read_offset() - prev_offset);

  // Check
  {
    perfetto::protovm::test::protos::TraceEntry decoded;
    decoded.ParseFromArray(blobElement0.data(),
                           static_cast<int>(blobElement0.size()));
    ASSERT_EQ(decoded.elements_size(), 1);
    ASSERT_EQ(decoded.elements(0).id(), 10);
    ASSERT_EQ(decoded.elements(0).value(), 10);
  }

  {
    perfetto::protovm::test::protos::TraceEntry decoded;
    decoded.ParseFromArray(blobElement1.data(),
                           static_cast<int>(blobElement1.size()));
    ASSERT_EQ(decoded.elements_size(), 1);
    ASSERT_EQ(decoded.elements(0).id(), 11);
    ASSERT_EQ(decoded.elements(0).value(), 11);
  }
}

TEST_F(VmTest, Experiment_CanMergeBlobs) {
  test::protos::Element element;
  element.set_id(10);
  element.set_value(11);

  auto elementSerialized = element.SerializeAsString();

  protozero::HeapBuffered<protozero::Message> message;
  message->AppendString(1, elementSerialized);

  auto serialized = message.SerializeAsString();

  test::protos::TraceEntry deserialized;
  deserialized.ParseFromString(serialized);

  ASSERT_EQ(deserialized.elements_size(), 1);
  ASSERT_EQ(deserialized.elements(0).id(), 10);
  ASSERT_EQ(deserialized.elements(0).value(), 11);
}

}  // namespace test
}  // namespace protovm
}  // namespace perfetto
