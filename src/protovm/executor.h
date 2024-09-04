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

#ifndef SRC_PROTOVM_EXECUTOR_H_
#define SRC_PROTOVM_EXECUTOR_H_

#include <cstdint>
#include <optional>
#include <tuple>

#include "protos/perfetto/protovm/instruction.pbzero.h"

#include "src/protovm/repeated_field_iterator_pair.h"
#include "src/protovm/ro_cursor.h"
#include "src/protovm/rw_cursor.h"
#include "src/protovm/status.h"

namespace perfetto {
namespace protovm {

using CursorEnum = perfetto::protos::pbzero::CursorEnum;

class AbstractExecutor {
 public:
  virtual std::tuple<RoCursor, RwCursor, Status> EnterField(
      RoCursor src,
      RwCursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      uint32_t field_id) const = 0;
  virtual std::tuple<RoCursor, RwCursor, Status> EnterRepeatedField(
      RoCursor src,
      RwCursor dst,
      CursorEnum selected_cursor,
      uint32_t field_id,
      uint32_t index) const = 0;
  virtual std::tuple<RoCursor, RwCursor, Status> EnterMappedRepeatedField(
      RoCursor src,
      RwCursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      uint32_t field_id,
      uint32_t map_key_field_id,
      uint32_t key) const = 0;
  virtual std::tuple<RepeatedFieldIteratorPair, Status> IterateRepeatedField(
      RoCursor src,
      RwCursor dst,
      CursorEnum selected_cursor,
      uint32_t field_id) const = 0;

  virtual std::tuple<uint64_t, Status> ReadRegister(uint8_t reg_id) const = 0;
  virtual Status WriteRegister(RoCursor src,
                               RwCursor dst,
                               CursorEnum selected_cursor,
                               uint8_t reg_id) = 0;

  virtual std::tuple<RwCursor, Status> Delete(RwCursor dst) = 0;
  virtual std::tuple<RwCursor, Status> Merge(RoCursor src, RwCursor dst) = 0;
  virtual std::tuple<RwCursor, Status> Set(RoCursor src, RwCursor dst) = 0;

  virtual ~AbstractExecutor();
};

class Executor final : public AbstractExecutor {
 public:
  ~Executor() override;

  std::tuple<RoCursor, RwCursor, Status> EnterField(
      RoCursor src,
      RwCursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      uint32_t field_id) const override {
    if (selected_cursor == CursorEnum::SRC) {
      auto status = src.EnterField(field_id);
      return {src, dst, status};
    }

    if (!create_if_not_exist && !dst.HasField(field_id)) {
      return {src, dst, Status::ERROR};
    }

    auto status = dst.EnterField(field_id);
    return {src, dst, status};
  }

  std::tuple<RoCursor, RwCursor, Status> EnterRepeatedField(
      RoCursor src,
      RwCursor dst,
      CursorEnum selected_cursor,
      uint32_t field_id,
      uint32_t index) const override {
    if (selected_cursor == CursorEnum::SRC) {
      auto status = src.EnterRepeatedField(field_id, index);
      return {src, dst, status};
    }

    auto status = dst.EnterRepeatedField(field_id, index);
    return {src, dst, status};
  }

  std::tuple<RoCursor, RwCursor, Status> EnterMappedRepeatedField(
      RoCursor src,
      RwCursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      uint32_t field_id,
      uint32_t map_key_field_id,
      uint32_t key) const override {
    // TODO: implement
    (void)src;
    (void)dst;
    (void)selected_cursor;
    (void)create_if_not_exist;
    (void)field_id;
    (void)map_key_field_id;
    (void)key;
    return {src, dst, Status::OK};
  }

  std::tuple<RepeatedFieldIteratorPair, Status> IterateRepeatedField(
      RoCursor src,
      RwCursor dst,
      CursorEnum selected_cursor,
      uint32_t field_id) const override {
    if (selected_cursor == CursorEnum::SRC) {
      auto [src_it, status] = src.IterateRepeatedField(field_id);
      PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
          status,
          std::make_tuple(RepeatedFieldIteratorPair(src_it, dst), status));
      return {RepeatedFieldIteratorPair(src_it, dst), Status::OK};
    }

    auto [dst_it, status] = dst.IterateRepeatedField(field_id);
    PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
        status,
        std::make_tuple(RepeatedFieldIteratorPair(src, dst_it), status));
    return {RepeatedFieldIteratorPair{src, dst_it}, Status::OK};
  }

  std::tuple<uint64_t, Status> ReadRegister(uint8_t reg_id) const override {
    if (reg_id >= registers_.size()) {
      return {-1, Status::ABORT};
    }
    if (!registers_[reg_id]) {
      return {-1, Status::ABORT};
    }
    return {*registers_[reg_id], Status::OK};
  }

  Status WriteRegister(RoCursor src,
                       RwCursor dst,
                       CursorEnum selected_cursor,
                       uint8_t reg_id) override {
    if (reg_id >= registers_.size()) {
      return Status::ABORT;
    }

    auto [value, status] = selected_cursor == CursorEnum::SRC
                               ? src.GetVarIntValue()
                               : dst.GetVarIntValue();
    PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

    registers_[reg_id] = value;
    return Status::OK;
  }

  std::tuple<RwCursor, Status> Delete(RwCursor dst) override {
    // TODO: implement
    return {dst, Status::OK};
  }

  std::tuple<RwCursor, Status> Merge(RoCursor src, RwCursor dst) override {
    // TODO: implement
    (void)src;
    return {dst, Status::OK};
  }

  std::tuple<RwCursor, Status> Set(RoCursor src, RwCursor dst) override {
    // TODO: implement
    (void)src;
    return {dst, Status::OK};
  }

 private:
  std::array<std::optional<uint64_t>, 32> registers_;
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_EXECUTOR_H_
