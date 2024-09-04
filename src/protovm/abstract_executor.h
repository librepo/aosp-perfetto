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

#ifndef SRC_PROTOVM_ABSTRACT_EXECUTOR_H_
#define SRC_PROTOVM_ABSTRACT_EXECUTOR_H_

#include <cstdint>
#include <tuple>

#include "protos/perfetto/protovm/instructions.pbzero.h"

#include "src/protovm/repeated_field_iterator_pair.h"
#include "src/protovm/ro_cursor.h"
#include "src/protovm/rw_proto.h"
#include "src/protovm/status.h"

namespace perfetto {
namespace protovm {

using CursorEnum = perfetto::protos::pbzero::CursorEnum;

class AbstractExecutor {
 public:
  virtual std::tuple<RoCursor, RwProto::Cursor, Status> EnterField(
      RoCursor src,
      RwProto::Cursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      uint32_t field_id) const = 0;
  virtual std::tuple<RoCursor, RwProto::Cursor, Status>
  EnterRepeatedFieldByIndex(RoCursor src,
                            RwProto::Cursor dst,
                            CursorEnum selected_cursor,
                            uint32_t field_id,
                            uint32_t index) const = 0;
  virtual std::tuple<RoCursor, RwProto::Cursor, Status> EnterRepeatedFieldByKey(
      RoCursor src,
      RwProto::Cursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      uint32_t field_id,
      uint32_t map_key_field_id,
      uint64_t key) const = 0;
  virtual std::tuple<RepeatedFieldIteratorPair, Status> IterateRepeatedField(
      RoCursor src,
      RwProto::Cursor dst,
      CursorEnum selected_cursor,
      uint32_t field_id) const = 0;

  virtual std::tuple<uint64_t, Status> ReadRegister(uint8_t reg_id) const = 0;
  virtual Status WriteRegister(RoCursor src,
                               RwProto::Cursor dst,
                               CursorEnum selected_cursor,
                               uint8_t reg_id) = 0;

  virtual Status Delete(RwProto::Cursor dst) = 0;
  virtual Status Merge(RoCursor src, RwProto::Cursor dst) = 0;
  virtual Status Set(RoCursor src, RwProto::Cursor dst) = 0;

  virtual ~AbstractExecutor();
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_ABSTRACT_EXECUTOR_H_
