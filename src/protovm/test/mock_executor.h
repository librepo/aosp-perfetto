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

#ifndef SRC_PROTOVM_TEST_MOCK_EXECUTOR_H_
#define SRC_PROTOVM_TEST_MOCK_EXECUTOR_H_

#include <cstdint>
#include <tuple>

#include "test/gtest_and_gmock.h"

#include "src/protovm/executor.h"
#include "src/protovm/ro_cursor.h"
#include "src/protovm/rw_proto.h"

namespace perfetto {
namespace protovm {
namespace test {

class MockExecutor : public AbstractExecutor {
 public:
  MOCK_CONST_METHOD4(
      IterateRepeatedField,
      std::tuple<RepeatedFieldIteratorPair, Status>(RoCursor src,
                                                    RwProto::Cursor dst,
                                                    CursorEnum selected_cursor,
                                                    uint32_t field_id));
  MOCK_CONST_METHOD5(
      EnterField,
      std::tuple<RoCursor, RwProto::Cursor, Status>(RoCursor src,
                                                    RwProto::Cursor dst,
                                                    CursorEnum selected_cursor,
                                                    bool create_if_not_exist,
                                                    uint32_t field_id));
  MOCK_CONST_METHOD5(
      EnterRepeatedField,
      std::tuple<RoCursor, RwProto::Cursor, Status>(RoCursor src,
                                                    RwProto::Cursor dst,
                                                    CursorEnum selected_cursor,
                                                    uint32_t field_id,
                                                    uint32_t index));
  MOCK_CONST_METHOD7(
      EnterMappedRepeatedField,
      std::tuple<RoCursor, RwProto::Cursor, Status>(RoCursor src,
                                                    RwProto::Cursor dst,
                                                    CursorEnum selected_cursor,
                                                    bool create_if_not_exist,
                                                    uint32_t field_id,
                                                    uint32_t map_key_field_id,
                                                    uint64_t key));
  MOCK_CONST_METHOD1(ReadRegister,
                     std::tuple<uint64_t, Status>(uint8_t reg_id));
  MOCK_METHOD4(WriteRegister,
               Status(RoCursor src,
                      RwProto::Cursor dst,
                      CursorEnum selected_cursor,
                      uint8_t reg_id));

  MOCK_METHOD1(Delete,
               std::tuple<RwProto::Cursor, Status>(RwProto::Cursor dst));
  MOCK_METHOD2(Merge,
               std::tuple<RwProto::Cursor, Status>(RoCursor src,
                                                   RwProto::Cursor dst));
  MOCK_METHOD2(Set,
               std::tuple<RwProto::Cursor, Status>(RoCursor src,
                                                   RwProto::Cursor dst));
};

}  // namespace test
}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_TEST_MOCK_EXECUTOR_H_
