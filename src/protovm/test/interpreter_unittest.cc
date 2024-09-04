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
#include "src/protovm/rw_cursor.h"
#include "src/protovm/test/mock_executor.h"
#include "src/protovm/test/sample_instructions.h"

namespace perfetto {
namespace protovm {
namespace test {

class InterpreterTest : public ::testing::Test {
 protected:
  MockExecutor executor;
  SampleInstructions sample_instructions;
};

TEST_F(InterpreterTest, NoInstructions) {
  EXPECT_CALL(executor, EnterField(testing::_, testing::_, testing::_,
                                   testing::_, testing::_))
      .Times(0);

  EXPECT_CALL(executor, EnterRepeatedField(testing::_, testing::_, testing::_,
                                           testing::_, testing::_))
      .Times(0);

  EXPECT_CALL(executor, IterateRepeatedField(testing::_, testing::_, testing::_,
                                             testing::_))
      .Times(0);

  EXPECT_CALL(executor, ReadRegister(testing::_)).Times(0);

  Interpreter interpreter(sample_instructions.NoInstructions(), executor);
  ASSERT_EQ(interpreter.Execute(RoCursor{}, RwCursor{}), Status::OK);
}

TEST_F(InterpreterTest, RegLoad) {
  EXPECT_CALL(executor,
              WriteRegister(testing::_, testing::_, testing::_, testing::_))
      .WillOnce(testing::Return(Status::OK));

  Interpreter interpreter(sample_instructions.RegLoad(), executor);
  ASSERT_EQ(interpreter.Execute(RoCursor{}, RwCursor{}), Status::OK);
}

TEST_F(InterpreterTest, Del) {
  EXPECT_CALL(executor, Delete(testing::_))
      .WillOnce(testing::Return(std::make_tuple(RwCursor{}, Status::OK)));

  Interpreter interpreter(sample_instructions.Delete(), executor);
  ASSERT_EQ(interpreter.Execute(RoCursor{}, RwCursor{}), Status::OK);
}

TEST_F(InterpreterTest, Merge) {
  EXPECT_CALL(executor, Merge(testing::_, testing::_))
      .WillOnce(testing::Return(std::make_tuple(RwCursor{}, Status::OK)));

  Interpreter interpreter(sample_instructions.Merge(), executor);
  ASSERT_EQ(interpreter.Execute(RoCursor{}, RwCursor{}), Status::OK);
}

TEST_F(InterpreterTest, Set) {
  EXPECT_CALL(executor, Set(testing::_, testing::_))
      .WillOnce(testing::Return(std::make_tuple(RwCursor{}, Status::OK)));

  Interpreter interpreter(sample_instructions.Set(), executor);
  ASSERT_EQ(interpreter.Execute(RoCursor{}, RwCursor{}), Status::OK);
}

TEST_F(InterpreterTest, Select_AccessAllFieldTypes) {
  {
    testing::InSequence seq;

    // enter field
    EXPECT_CALL(executor, EnterField(testing::_, testing::_, testing::_,
                                     testing::_, testing::_))
        .WillOnce(testing::Return(
            std::make_tuple(RoCursor{}, RwCursor{}, Status::OK)));

    // enter repeated field
    EXPECT_CALL(executor, EnterRepeatedField(testing::_, testing::_, testing::_,
                                             testing::_, testing::_))
        .WillOnce(testing::Return(
            std::make_tuple(RoCursor{}, RwCursor{}, Status::OK)));

    // enter mapped repeated field
    EXPECT_CALL(executor, ReadRegister(testing::_))
        .WillOnce(testing::Return(std::make_tuple(0, Status::OK)));

    EXPECT_CALL(executor, EnterMappedRepeatedField(
                              testing::_, testing::_, testing::_, testing::_,
                              testing::_, testing::_, testing::_))
        .WillOnce(testing::Return(
            std::make_tuple(RoCursor{}, RwCursor{}, Status::OK)));

    // iterate repeated fields
    auto [src_it_two_elements, status] =
        RoCursor{SamplePackets{}.TraceEntryWithTwoElements()}
            .IterateRepeatedField(protos::TraceEntry::kElementsFieldNumber);
    ASSERT_EQ(status, Status::OK);
    EXPECT_CALL(executor, IterateRepeatedField(testing::_, testing::_,
                                               testing::_, testing::_))
        .WillOnce(testing::Return(std::make_tuple(
            RepeatedFieldIteratorPair{src_it_two_elements, RwCursor{}},
            Status::OK)));

    // execute nested instruction (reg_load)
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .Times(2)
        .WillRepeatedly(testing::Return(Status::OK));
  }

  Interpreter interpreter(sample_instructions.Select_AllFieldTypes(), executor);
  ASSERT_EQ(interpreter.Execute(RoCursor{}, RwCursor{}), Status::OK);
}

TEST_F(InterpreterTest, Select_ExecutesNestedInstructions) {
  {
    testing::InSequence seq;

    // iterate repeated fields
    auto [src_it_two_elements, status] =
        RoCursor{SamplePackets{}.TraceEntryWithTwoElements()}
            .IterateRepeatedField(protos::TraceEntry::kElementsFieldNumber);
    ASSERT_EQ(status, Status::OK);
    EXPECT_CALL(executor, IterateRepeatedField(testing::_, testing::_,
                                               testing::_, testing::_))
        .WillOnce(testing::Return(std::make_tuple(
            RepeatedFieldIteratorPair{src_it_two_elements, RwCursor{}},
            Status::OK)));  // TODO: use actual data
                            // instead of hackish mock

    // repeated field #1
    {
      // nested instruction #1
      EXPECT_CALL(executor,
                  WriteRegister(testing::_, testing::_, testing::_, 10))
          .WillOnce(testing::Return(Status::OK));

      // nested instruction #2
      EXPECT_CALL(executor,
                  WriteRegister(testing::_, testing::_, testing::_, 11))
          .WillOnce(testing::Return(Status::OK));
    }

    // repeated field #2
    {
      // nested instruction #1
      EXPECT_CALL(executor,
                  WriteRegister(testing::_, testing::_, testing::_, 10))
          .WillOnce(testing::Return(Status::OK));

      // nested instruction #2
      EXPECT_CALL(executor,
                  WriteRegister(testing::_, testing::_, testing::_, 11))
          .WillOnce(testing::Return(Status::OK));
    }
  }

  Interpreter interpreter(
      sample_instructions.Select_ExecutesNestedInstructions(), executor);
  ASSERT_EQ(interpreter.Execute(RoCursor{}, RwCursor{}), Status::OK);
}

TEST_F(InterpreterTest, Select_CanBreakOuterNestedInstructions) {
  {
    testing::InSequence seq;

    // root instruction
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .WillOnce(testing::Return(Status::OK));

    // nested instruction #1: ok
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .WillOnce(testing::Return(Status::OK));

    // nested instruction #2: failing select
    EXPECT_CALL(executor, EnterField(testing::_, testing::_, testing::_,
                                     testing::_, testing::_))
        .WillOnce(testing::Return(
            std::make_tuple(RoCursor{}, RwCursor{}, Status::ERROR)));

    // nested select #3: skipped because select above failed
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .Times(0);
  }

  Interpreter interpreter(
      sample_instructions.Select_CanBreakOuterNestedInstructions(), executor);
  ASSERT_EQ(interpreter.Execute(RoCursor{}, RwCursor{}), Status::OK);
}

TEST_F(InterpreterTest,
       AbortLevel_default_is_SKIP_CURRENT_INSTRUCTION_AND_BREAK_OUTER) {
  {
    testing::InSequence seq;

    EXPECT_CALL(executor, WriteRegister(testing::_, testing::_, testing::_, 10))
        .WillOnce(testing::Return(Status::ERROR));

    // dont' execute following instruction (break outer)
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .Times(0);
  }

  Interpreter interpreter(sample_instructions.AbortLevel_default(), executor);
  ASSERT_EQ(interpreter.Execute(RoCursor{}, RwCursor{}), Status::OK);
}

TEST_F(InterpreterTest, AbortLevel_SKIP_CURRENT_INSTRUCTION) {
  {
    testing::InSequence seq;

    EXPECT_CALL(executor, WriteRegister(testing::_, testing::_, testing::_, 10))
        .WillOnce(testing::Return(Status::ERROR));

    // execute following insruction in spite of failure
    EXPECT_CALL(executor, WriteRegister(testing::_, testing::_, testing::_, 11))
        .WillOnce(testing::Return(Status::OK));
  }

  Interpreter interpreter(
      sample_instructions.AbortLevel_SKIP_CURRENT_INSTRUCTION(), executor);
  ASSERT_EQ(interpreter.Execute(RoCursor{}, RwCursor{}), Status::OK);
}

TEST_F(InterpreterTest, AbortLevel_SKIP_CURRENT_INSTRUCTION_AND_BREAK_OUTER) {
  {
    testing::InSequence seq;

    EXPECT_CALL(executor, WriteRegister(testing::_, testing::_, testing::_, 10))
        .WillOnce(testing::Return(Status::ERROR));

    // don't execute following instruction (break outer)
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .Times(0);
  }

  Interpreter interpreter(
      sample_instructions.AbortLevel_SKIP_CURRENT_INSTRUCTION_AND_BREAK_OUTER(),
      executor);
  ASSERT_EQ(interpreter.Execute(RoCursor{}, RwCursor{}), Status::OK);
}

TEST_F(InterpreterTest, AbortLevel_ABORT) {
  {
    testing::InSequence seq;

    EXPECT_CALL(executor, WriteRegister(testing::_, testing::_, testing::_, 10))
        .WillOnce(testing::Return(Status::ERROR));

    // don't execute following instructions
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .Times(0);
  }

  Interpreter interpreter(sample_instructions.AbortLevel_ABORT(), executor);
  ASSERT_EQ(interpreter.Execute(RoCursor{}, RwCursor{}), Status::ABORT);
}

// TODO: cursor selection (default: SRC, explicit SRC or DST). Test it in prod
// Executor.

}  // namespace test
}  // namespace protovm
}  // namespace perfetto
