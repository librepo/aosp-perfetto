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

#include <tuple>

#include "src/protovm/test/protos/incremental_trace.pb.h"
#include "src/protovm/test/sample_packets.h"
#include "test/gtest_and_gmock.h"

#include "src/protovm/interpreter.h"
#include "src/protovm/repeated_field_iterator_pair.h"
#include "src/protovm/ro_cursor.h"
#include "src/protovm/rw_proto.h"
#include "src/protovm/test/mock_executor.h"
#include "src/protovm/test/sample_instructions.h"
#include "src/protovm/test/utils.h"

namespace perfetto {
namespace protovm {
namespace test {

class InterpreterTest : public ::testing::Test {
 protected:
  MockExecutor executor;
};

TEST_F(InterpreterTest, NoInstructions) {
  EXPECT_CALL(executor, EnterField(testing::_, testing::_, testing::_,
                                   testing::_, testing::_))
      .Times(0);

  EXPECT_CALL(executor,
              EnterRepeatedFieldByIndex(testing::_, testing::_, testing::_,
                                        testing::_, testing::_))
      .Times(0);

  EXPECT_CALL(executor, IterateRepeatedField(testing::_, testing::_, testing::_,
                                             testing::_))
      .Times(0);

  EXPECT_CALL(executor, ReadRegister(testing::_)).Times(0);

  Interpreter interpreter(
      SampleInstructions::NoInstructions().SerializeAsString(), executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kOk);
}

TEST_F(InterpreterTest, RegLoad) {
  EXPECT_CALL(executor,
              WriteRegister(testing::_, testing::_, testing::_, testing::_))
      .WillOnce(testing::Return(Status::kOk));

  Interpreter interpreter(SampleInstructions::RegLoad().SerializeAsString(),
                          executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kOk);
}

TEST_F(InterpreterTest, Del) {
  EXPECT_CALL(executor, Delete(testing::_))
      .WillOnce(testing::Return(Status::kOk));

  Interpreter interpreter(SampleInstructions::Delete().SerializeAsString(),
                          executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kOk);
}

TEST_F(InterpreterTest, Merge) {
  EXPECT_CALL(executor, Merge(testing::_, testing::_))
      .WillOnce(testing::Return(Status::kOk));

  Interpreter interpreter(SampleInstructions::Merge().SerializeAsString(),
                          executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kOk);
}

TEST_F(InterpreterTest, Set) {
  EXPECT_CALL(executor, Set(testing::_, testing::_))
      .WillOnce(testing::Return(Status::kOk));

  Interpreter interpreter(SampleInstructions::Set().SerializeAsString(),
                          executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kOk);
}

TEST_F(InterpreterTest, Select_AllCursorTypes) {
  {
    testing::InSequence seq;

    // Default (SRC)
    EXPECT_CALL(executor, EnterField(testing::_, testing::_, CursorEnum::SRC,
                                     testing::_, 1))
        .WillOnce(testing::Return(
            std::make_tuple(RoCursor{}, RwProto::Cursor{}, Status::kOk)));

    // SRC
    EXPECT_CALL(executor, EnterField(testing::_, testing::_, CursorEnum::SRC,
                                     testing::_, 2))
        .WillOnce(testing::Return(
            std::make_tuple(RoCursor{}, RwProto::Cursor{}, Status::kOk)));

    // DST
    EXPECT_CALL(executor, EnterField(testing::_, testing::_, CursorEnum::DST,
                                     testing::_, 3))
        .WillOnce(testing::Return(
            std::make_tuple(RoCursor{}, RwProto::Cursor{}, Status::kOk)));
  }

  Interpreter interpreter(
      SampleInstructions::Select_AllCursorTypes().SerializeAsString(),
      executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kOk);
}

TEST_F(InterpreterTest, Select_AccessAllFieldTypes) {
  auto proto_entry_with_two_elements =
      SamplePackets::TraceEntryWithTwoElements().SerializeAsString();

  {
    testing::InSequence seq;

    // enter field
    EXPECT_CALL(executor, EnterField(testing::_, testing::_, testing::_,
                                     testing::_, testing::_))
        .WillOnce(testing::Return(
            std::make_tuple(RoCursor{}, RwProto::Cursor{}, Status::kOk)));

    // enter repeated field
    EXPECT_CALL(executor,
                EnterRepeatedFieldByIndex(testing::_, testing::_, testing::_,
                                          testing::_, testing::_))
        .WillOnce(testing::Return(
            std::make_tuple(RoCursor{}, RwProto::Cursor{}, Status::kOk)));

    // enter mapped repeated field
    EXPECT_CALL(executor, ReadRegister(testing::_))
        .WillOnce(testing::Return(std::make_tuple(0, Status::kOk)));

    EXPECT_CALL(executor, EnterRepeatedFieldByKey(
                              testing::_, testing::_, testing::_, testing::_,
                              testing::_, testing::_, testing::_))
        .WillOnce(testing::Return(
            std::make_tuple(RoCursor{}, RwProto::Cursor{}, Status::kOk)));

    // iterate repeated fields
    auto [src_it_two_elements, status] =
        RoCursor{AsConstBytes(proto_entry_with_two_elements)}
            .IterateRepeatedField(protos::TraceEntry::kElementsFieldNumber);
    ASSERT_EQ(status, Status::kOk);
    EXPECT_CALL(executor, IterateRepeatedField(testing::_, testing::_,
                                               testing::_, testing::_))
        .WillOnce(testing::Return(std::make_tuple(
            RepeatedFieldIteratorPair{src_it_two_elements, RwProto::Cursor{}},
            Status::kOk)));

    // execute nested instruction (reg_load)
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .Times(2)
        .WillRepeatedly(testing::Return(Status::kOk));
  }

  Interpreter interpreter(
      SampleInstructions::Select_AllFieldTypes().SerializeAsString(), executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kOk);
}

TEST_F(InterpreterTest, Select_ExecutesNestedInstructions) {
  auto proto_entry_with_two_elementes =
      SamplePackets::TraceEntryWithTwoElements().SerializeAsString();

  {
    testing::InSequence seq;

    // iterate repeated fields
    auto [src_it_two_elements, status] =
        RoCursor{AsConstBytes(proto_entry_with_two_elementes)}
            .IterateRepeatedField(protos::TraceEntry::kElementsFieldNumber);
    ASSERT_EQ(status, Status::kOk);
    EXPECT_CALL(executor, IterateRepeatedField(testing::_, testing::_,
                                               testing::_, testing::_))
        .WillOnce(testing::Return(std::make_tuple(
            RepeatedFieldIteratorPair{src_it_two_elements, RwProto::Cursor{}},
            Status::kOk)));

    // repeated field #1
    {
      // nested instruction #1
      EXPECT_CALL(executor,
                  WriteRegister(testing::_, testing::_, testing::_, 10))
          .WillOnce(testing::Return(Status::kOk));

      // nested instruction #2
      EXPECT_CALL(executor,
                  WriteRegister(testing::_, testing::_, testing::_, 11))
          .WillOnce(testing::Return(Status::kOk));
    }

    // repeated field #2
    {
      // nested instruction #1
      EXPECT_CALL(executor,
                  WriteRegister(testing::_, testing::_, testing::_, 10))
          .WillOnce(testing::Return(Status::kOk));

      // nested instruction #2
      EXPECT_CALL(executor,
                  WriteRegister(testing::_, testing::_, testing::_, 11))
          .WillOnce(testing::Return(Status::kOk));
    }
  }

  Interpreter interpreter(
      SampleInstructions::Select_ExecutesNestedInstructions()
          .SerializeAsString(),
      executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kOk);
}

TEST_F(InterpreterTest, Select_CanBreakOuterNestedInstructions) {
  {
    testing::InSequence seq;

    // root instruction
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .WillOnce(testing::Return(Status::kOk));

    // nested instruction #1: ok
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .WillOnce(testing::Return(Status::kOk));

    // nested instruction #2: failing select
    EXPECT_CALL(executor, EnterField(testing::_, testing::_, testing::_,
                                     testing::_, testing::_))
        .WillOnce(testing::Return(
            std::make_tuple(RoCursor{}, RwProto::Cursor{}, Status::kError)));

    // nested select #3: skipped because select above failed
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .Times(0);
  }

  Interpreter interpreter(
      SampleInstructions::Select_CanBreakOuterNestedInstructions()
          .SerializeAsString(),
      executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kOk);
}

TEST_F(InterpreterTest,
       AbortLevel_default_is_SKIP_CURRENT_INSTRUCTION_AND_BREAK_OUTER) {
  {
    testing::InSequence seq;

    EXPECT_CALL(executor, WriteRegister(testing::_, testing::_, testing::_, 10))
        .WillOnce(testing::Return(Status::kError));

    // dont' execute following instruction (break outer)
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .Times(0);
  }

  Interpreter interpreter(
      SampleInstructions::AbortLevel_default().SerializeAsString(), executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kOk);
}

TEST_F(InterpreterTest, AbortLevel_SKIP_CURRENT_INSTRUCTION) {
  {
    testing::InSequence seq;

    EXPECT_CALL(executor, WriteRegister(testing::_, testing::_, testing::_, 10))
        .WillOnce(testing::Return(Status::kError));

    // execute following instruction in spite of failure
    EXPECT_CALL(executor, WriteRegister(testing::_, testing::_, testing::_, 11))
        .WillOnce(testing::Return(Status::kOk));
  }

  Interpreter interpreter(
      SampleInstructions::AbortLevel_SKIP_CURRENT_INSTRUCTION()
          .SerializeAsString(),
      executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kOk);
}

TEST_F(InterpreterTest, AbortLevel_SKIP_CURRENT_INSTRUCTION_AND_BREAK_OUTER) {
  {
    testing::InSequence seq;

    EXPECT_CALL(executor, WriteRegister(testing::_, testing::_, testing::_, 10))
        .WillOnce(testing::Return(Status::kError));

    // don't execute following instruction (break outer)
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .Times(0);
  }

  Interpreter interpreter(
      SampleInstructions::AbortLevel_SKIP_CURRENT_INSTRUCTION_AND_BREAK_OUTER()
          .SerializeAsString(),
      executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kOk);
}

TEST_F(InterpreterTest, AbortLevel_ABORT) {
  {
    testing::InSequence seq;

    EXPECT_CALL(executor, WriteRegister(testing::_, testing::_, testing::_, 10))
        .WillOnce(testing::Return(Status::kError));

    // don't execute following instructions
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .Times(0);
  }

  Interpreter interpreter(
      SampleInstructions::AbortLevel_ABORT().SerializeAsString(), executor);
  ASSERT_EQ(interpreter.Run(RoCursor{}, RwProto::Cursor{}), Status::kAbort);
}

}  // namespace test
}  // namespace protovm
}  // namespace perfetto
