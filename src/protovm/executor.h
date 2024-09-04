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

#include "protos/perfetto/protovm/vm_program.pbzero.h"

#include "src/protovm/repeated_field_iterator_pair.h"
#include "src/protovm/ro_cursor.h"
#include "src/protovm/rw_proto.h"
#include "src/protovm/status.h"

namespace perfetto {
namespace protovm {

using CursorEnum = perfetto::protos::pbzero::VmCursorEnum;

// Executor's methods are virtual to be overridden in tests
class Executor {
 public:
  virtual ~Executor();

  virtual std::tuple<RoCursor, RwProto::Cursor, Status> EnterField(
      RoCursor src,
      RwProto::Cursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      uint32_t field_id) const {
    if (selected_cursor == CursorEnum::SRC) {
      auto status = src.EnterField(field_id);
      return {src, dst, status};
    }

    auto [has_field, status_has_field] = dst.HasField(field_id);
    PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
        status_has_field, std::make_tuple(src, dst, status_has_field));

    if (!has_field && !create_if_not_exist) {
      return {src, dst, Status::kError};
    }

    auto status_enter = dst.EnterField(field_id);
    return {src, dst, status_enter};
  }

  virtual std::tuple<RoCursor, RwProto::Cursor, Status>
  EnterRepeatedFieldByIndex(RoCursor src,
                            RwProto::Cursor dst,
                            CursorEnum selected_cursor,
                            uint32_t field_id,
                            uint32_t index) const {
    if (selected_cursor == CursorEnum::SRC) {
      auto status = src.EnterRepeatedFieldByIndex(field_id, index);
      return {src, dst, status};
    }

    auto status = dst.EnterRepeatedFieldByIndex(field_id, index);
    return {src, dst, status};
  }

  virtual std::tuple<RoCursor, RwProto::Cursor, Status> EnterRepeatedFieldByKey(
      RoCursor src,
      RwProto::Cursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      uint32_t field_id,
      uint32_t map_key_field_id,
      uint64_t key) const {
    if (selected_cursor == CursorEnum::SRC) {
      PERFETTO_ELOG(
          "Mapped repeated fields are currently supported only in RwProto");
      return {src, dst, Status::kAbort};
    }

    auto [has_field, status_has_field] = dst.HasField(field_id);
    PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
        status_has_field, std::make_tuple(src, dst, status_has_field));

    if (!has_field && !create_if_not_exist) {
      return {src, dst, Status::kError};
    }

    auto status_enter =
        dst.EnterRepeatedFieldByKey(field_id, map_key_field_id, key);
    return {src, dst, status_enter};
  }

  virtual std::tuple<RepeatedFieldIteratorPair, Status> IterateRepeatedField(
      RoCursor src,
      RwProto::Cursor dst,
      CursorEnum selected_cursor,
      uint32_t field_id) const {
    if (selected_cursor == CursorEnum::SRC) {
      auto [src_it, status] = src.IterateRepeatedField(field_id);
      PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
          status,
          std::make_tuple(RepeatedFieldIteratorPair(src_it, dst), status));
      return {RepeatedFieldIteratorPair(src_it, dst), Status::kOk};
    }

    auto [dst_it, status] = dst.IterateRepeatedField(field_id);
    PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
        status,
        std::make_tuple(RepeatedFieldIteratorPair(src, dst_it), status));
    return {RepeatedFieldIteratorPair{src, dst_it}, Status::kOk};
  }

  virtual std::tuple<uint64_t, Status> ReadRegister(uint8_t reg_id) const {
    if (reg_id >= registers_.size()) {
      return {-1, Status::kAbort};
    }
    if (!registers_[reg_id]) {
      return {-1, Status::kAbort};
    }
    return {*registers_[reg_id], Status::kOk};
  }

  virtual Status WriteRegister(RoCursor src,
                               RwProto::Cursor dst,
                               CursorEnum selected_cursor,
                               uint8_t reg_id) {
    if (reg_id >= registers_.size()) {
      return Status::kAbort;
    }

    auto [scalar, status] =
        selected_cursor == CursorEnum::SRC ? src.GetScalar() : dst.GetScalar();
    PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

    registers_[reg_id] = scalar.value;
    return Status::kOk;
  }

  virtual Status Delete(RwProto::Cursor dst) { return dst.Delete(); }

  virtual Status Merge(RoCursor src, RwProto::Cursor dst) {
    if (!src.IsBytes()) {
      PERFETTO_ELOG(
          "Attempted MERGE operation but src cursor has incompatible data "
          "type");
      return Status::kAbort;
    }

    auto [bytes, status] = src.GetBytes();
    return dst.Merge(bytes);
  }

  virtual Status Set(RoCursor src, RwProto::Cursor dst) {
    if (src.IsScalar()) {
      auto [scalar, status] = src.GetScalar();
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status);
      return dst.SetScalar(scalar);
    }

    if (src.IsBytes()) {
      auto [bytes, status] = src.GetBytes();
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status);
      return dst.SetBytes(bytes);
    }

    PERFETTO_ELOG("Attempted SET operation but src cursor has no valid data");
    return Status::kAbort;
  }

 private:
  std::array<std::optional<uint64_t>, 32> registers_;
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_EXECUTOR_H_
