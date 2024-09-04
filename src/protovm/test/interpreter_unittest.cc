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

#include "test/gtest_and_gmock.h"

#include "src/protovm/executor.h"
#include "src/protovm/interpreter.h"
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
  ASSERT_TRUE(interpreter.Execute(ReadCursor{}, WriteCursor{}));
}

TEST_F(InterpreterTest, RegLoad) {
  EXPECT_CALL(executor,
              WriteRegister(testing::_, testing::_, testing::_, testing::_))
      .WillOnce(testing::Return(Status::OK));

  Interpreter interpreter(sample_instructions.RegLoad(), executor);
  ASSERT_TRUE(interpreter.Execute(ReadCursor{}, WriteCursor{}));
}

TEST_F(InterpreterTest, Del) {
  EXPECT_CALL(executor, Delete(testing::_))
      .WillOnce(testing::Return(std::make_tuple(WriteCursor{}, Status::OK)));

  Interpreter interpreter(sample_instructions.Delete(), executor);
  ASSERT_TRUE(interpreter.Execute(ReadCursor{}, WriteCursor{}));
}

TEST_F(InterpreterTest, Merge) {
  EXPECT_CALL(executor, Merge(testing::_, testing::_))
      .WillOnce(testing::Return(std::make_tuple(WriteCursor{}, Status::OK)));

  Interpreter interpreter(sample_instructions.Merge(), executor);
  ASSERT_TRUE(interpreter.Execute(ReadCursor{}, WriteCursor{}));
}

TEST_F(InterpreterTest, Set) {
  EXPECT_CALL(executor, Set(testing::_, testing::_))
      .WillOnce(testing::Return(std::make_tuple(WriteCursor{}, Status::OK)));

  Interpreter interpreter(sample_instructions.Set(), executor);
  ASSERT_TRUE(interpreter.Execute(ReadCursor{}, WriteCursor{}));
}

TEST_F(InterpreterTest, Select_AllFieldTypes) {
  {
    testing::InSequence seq;

    // enter field
    EXPECT_CALL(executor, EnterField(testing::_, testing::_, testing::_,
                                     testing::_, testing::_))
        .WillOnce(testing::Return(
            std::make_tuple(ReadCursor{}, WriteCursor{}, Status::OK)));

    // enter repeated field
    EXPECT_CALL(executor, EnterRepeatedField(testing::_, testing::_, testing::_,
                                             testing::_, testing::_))
        .WillOnce(testing::Return(
            std::make_tuple(ReadCursor{}, WriteCursor{}, Status::OK)));

    // enter mapped repeated field
    EXPECT_CALL(executor, ReadRegister(testing::_))
        .WillOnce(testing::Return(std::make_tuple(0, Status::OK)));

    EXPECT_CALL(executor, EnterMappedRepeatedField(
                              testing::_, testing::_, testing::_, testing::_,
                              testing::_, testing::_, testing::_))
        .WillOnce(testing::Return(
            std::make_tuple(ReadCursor{}, WriteCursor{}, Status::OK)));

    // iterate repeated fields
    EXPECT_CALL(executor, IterateRepeatedField(testing::_, testing::_,
                                               testing::_, testing::_))
        .WillOnce(testing::Return(std::make_tuple(
            RepeatedFieldIterator{}, Status::OK)));  // TODO: use actual data
                                                     // instead of hackish mock

    // execute nested instruction (reg_load)
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .Times(2)
        .WillRepeatedly(testing::Return(Status::OK));
  }

  Interpreter interpreter(sample_instructions.Select_AllFieldTypes(), executor);
  ASSERT_TRUE(interpreter.Execute(ReadCursor{}, WriteCursor{}));
}

TEST_F(InterpreterTest, Select_ExecutesNestedInstructions) {
  {
    testing::InSequence seq;

    // iterate repeated fields
    EXPECT_CALL(executor, IterateRepeatedField(testing::_, testing::_,
                                               testing::_, testing::_))
        .WillOnce(testing::Return(std::make_tuple(
            RepeatedFieldIterator{}, Status::OK)));  // TODO: use actual data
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
  ASSERT_TRUE(interpreter.Execute(ReadCursor{}, WriteCursor{}));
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
            std::make_tuple(ReadCursor{}, WriteCursor{}, Status::ERROR)));

    // nested select #3: skipped because select above failed
    EXPECT_CALL(executor,
                WriteRegister(testing::_, testing::_, testing::_, testing::_))
        .Times(0);
  }

  Interpreter interpreter(
      sample_instructions.Select_CanBreakOuterNestedInstructions(), executor);
  ASSERT_TRUE(interpreter.Execute(ReadCursor{}, WriteCursor{}));
}

// TODO: Del_UpdatesDstCursor
// TODO: cursor selection (default: SRC, explicit SRC or DST)
// TODO: abort level (skip current, break, abort) also test break as default

}  // namespace test
}  // namespace protovm
}  // namespace perfetto
