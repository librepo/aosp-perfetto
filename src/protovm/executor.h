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

#include "read_cursor.h"

namespace perfetto {
namespace protovm {

using CursorEnum = perfetto::protos::pbzero::CursorEnum;

class WriteCursor {
 public:
  bool HasField(uint32_t) const { return true; }
  void EnterField(uint32_t) {}
  bool HasRepeatedField(uint32_t, uint32_t) const { return true; }
  void EnterRepeatedField(uint32_t, uint32_t) {}
  std::optional<uint64_t> GetVarIntValue() const { return std::nullopt; }
};

class RepeatedFieldIterator {
 public:
  RepeatedFieldIterator& operator++() {
    ++increments;
    return *this;
  }
  std::tuple<ReadCursor, WriteCursor> operator*() const {
    return std::make_tuple(ReadCursor{}, WriteCursor{});
  }
  explicit operator bool() const { return increments < 2 ? true : false; }

 private:
  int increments = 0;
};

class AbstractExecutor {
 public:
  virtual RepeatedFieldIterator IterateRepeatedField(
      ReadCursor src,
      WriteCursor dst,
      CursorEnum selected_cursor,
      uint32_t field_id) const = 0;
  virtual std::tuple<ReadCursor, WriteCursor, bool> EnterField(
      ReadCursor src,
      WriteCursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      uint32_t field_id) const = 0;
  virtual std::tuple<ReadCursor, WriteCursor, bool> EnterRepeatedField(
      ReadCursor src,
      WriteCursor dst,
      CursorEnum selected_cursor,
      uint32_t field_id,
      uint32_t index) const = 0;
  virtual std::tuple<ReadCursor, WriteCursor, bool> EnterMappedRepeatedField(
      ReadCursor src,
      WriteCursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      uint32_t field_id,
      uint32_t map_key_field_id,
      uint32_t key) const = 0;

  virtual std::optional<uint64_t> ReadRegister(uint8_t reg_id) const = 0;
  virtual bool WriteRegister(ReadCursor src,
                             WriteCursor dst,
                             CursorEnum selected_cursor,
                             uint8_t reg_id) = 0;

  virtual std::tuple<WriteCursor, bool> Delete(WriteCursor dst) = 0;
  virtual std::tuple<WriteCursor, bool> Merge(ReadCursor src,
                                              WriteCursor dst) = 0;
  virtual std::tuple<WriteCursor, bool> Set(ReadCursor src,
                                            WriteCursor dst) = 0;

  virtual ~AbstractExecutor();
};

class Executor final : public AbstractExecutor {
 public:
  RepeatedFieldIterator IterateRepeatedField(ReadCursor src,
                                             WriteCursor dst,
                                             CursorEnum selected_cursor,
                                             uint32_t field_id) const override;

  std::tuple<ReadCursor, WriteCursor, bool> EnterField(
      ReadCursor src,
      WriteCursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      uint32_t field_id) const override {
    if (selected_cursor == CursorEnum::SRC) {
      auto new_src = src;
      bool ok = new_src.EnterField(field_id);
      return {new_src, dst, ok};
    }

    if (!create_if_not_exist && !dst.HasField(field_id)) {
      return {src, dst, false};
    }

    auto new_dst = dst;
    new_dst.EnterField(field_id);
    return {src, new_dst, true};
  }

  std::tuple<ReadCursor, WriteCursor, bool> EnterRepeatedField(
      ReadCursor src,
      WriteCursor dst,
      CursorEnum selected_cursor,
      uint32_t field_id,
      uint32_t index) const override {
    if (selected_cursor == CursorEnum::SRC) {
      auto new_src = src;
      bool ok = new_src.EnterRepeatedField(field_id, index);
      return {new_src, dst, ok};
    }

    if (!dst.HasRepeatedField(field_id, index)) {
      return {src, dst, false};
    }

    auto new_dst = dst;
    new_dst.EnterRepeatedField(field_id, index);
    return {src, dst, true};
  }

  std::tuple<ReadCursor, WriteCursor, bool> EnterMappedRepeatedField(
      ReadCursor src,
      WriteCursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      uint32_t field_id,
      uint32_t map_key_field_id,
      uint32_t key) const override {
    (void)src;
    (void)dst;
    (void)selected_cursor;
    (void)create_if_not_exist;
    (void)field_id;
    (void)map_key_field_id;
    (void)key;
    return {src, dst, true};
  }

  std::optional<uint64_t> ReadRegister(uint8_t reg_id) const override {
    if (reg_id >= registers_.size()) {
      return std::nullopt;
    }
    return registers_[reg_id];
  }

  bool WriteRegister(ReadCursor src,
                     WriteCursor dst,
                     CursorEnum selected_cursor,
                     uint8_t reg_id) override {
    if (reg_id >= registers_.size()) {
      return false;
    }

    auto value = selected_cursor == CursorEnum::SRC ? src.GetVarIntValue()
                                                    : dst.GetVarIntValue();
    if (!value.has_value()) {
      return false;
    }

    registers_[reg_id] = value;
    return true;
  }

  std::tuple<WriteCursor, bool> Delete(WriteCursor dst) override {
    return {dst, true};
  }

  std::tuple<WriteCursor, bool> Merge(ReadCursor src,
                                      WriteCursor dst) override {
    (void)src;
    return {dst, true};
  }

  std::tuple<WriteCursor, bool> Set(ReadCursor src, WriteCursor dst) override {
    (void)src;
    return {dst, true};
  }

 private:
  std::array<std::optional<uint64_t>, 32> registers_;
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_EXECUTOR_H_
