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

#ifndef SRC_PROTOVM_RO_CURSOR_H_
#define SRC_PROTOVM_RO_CURSOR_H_

#include <cstdint>
#include <tuple>
#include <variant>

#include "perfetto/base/logging.h"
#include "perfetto/protozero/field.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/proto_utils.h"

#include "src/protovm/status.h"

namespace perfetto {
namespace protovm {

class RoCursor {
 public:
  class RepeatedFieldIterator {
   public:
    RepeatedFieldIterator()
        : decoder_{protozero::ConstBytes{}}, field_id_{0}, field_{Advance()} {
      assert(!field_.valid());
    }

    explicit RepeatedFieldIterator(protozero::ProtoDecoder decoder,
                                   uint32_t field_id)
        : decoder_(decoder), field_id_(field_id), field_{Advance()} {}

    RepeatedFieldIterator& operator++() {
      field_ = Advance();
      return *this;
    }

    RoCursor operator*() { return RoCursor(field_); }

    explicit operator bool() const { return field_.valid(); }

   private:
    protozero::ProtoDecoder decoder_;
    uint32_t field_id_;
    protozero::Field field_;

    protozero::Field Advance() {
      auto field = decoder_.ReadField();
      while (field) {
        if (field.id() == field_id_) {
          break;
        }
        field = decoder_.ReadField();
      }
      return field;
    }
  };

  RoCursor() {}
  explicit RoCursor(protozero::ConstBytes data) : data_{data} {}
  explicit RoCursor(protozero::Field data) : data_{data} {}

  Status EnterField(uint32_t field_id) {
    auto [data, status] = GetLengthDelimitedData();
    PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

    protozero::ProtoDecoder decoder(data);

    for (auto field = decoder.ReadField(); field.valid();
         field = decoder.ReadField()) {
      if (field.id() == field_id) {
        data_ = field;
        return Status::kOk;
      }
    }

    return Status::kError;
  }

  Status EnterRepeatedField(uint32_t field_id, uint32_t index) {
    auto [data, status] = GetLengthDelimitedData();
    PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

    protozero::ProtoDecoder decoder(data);

    uint32_t current_index = 0;

    for (auto field = decoder.ReadField(); field.valid();
         field = decoder.ReadField()) {
      if (field.id() != field_id) {
        continue;
      }

      if (current_index == index) {
        data_ = field.as_bytes();
        return Status::kOk;
      }

      ++current_index;
    }

    return Status::kError;
  }

  std::tuple<RepeatedFieldIterator, Status> IterateRepeatedField(
      uint32_t field_id) {
    auto [data, status] = GetLengthDelimitedData();
    PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
        status, std::make_tuple(RepeatedFieldIterator{}, status));
    protozero::ProtoDecoder decoder(data);
    return {RepeatedFieldIterator(decoder, field_id), Status::kOk};
  }

  bool IsVarInt() const {
    if (!std::holds_alternative<protozero::Field>(data_)) {
      return false;
    }

    auto& field = std::get<protozero::Field>(data_);
    return field.type() == protozero::proto_utils::ProtoWireType::kVarInt;
  }

  bool IsBytes() const {
    if (std::holds_alternative<protozero::ConstBytes>(data_)) {
      return true;
    }

    auto& field = std::get<protozero::Field>(data_);
    return field.type() ==
           protozero::proto_utils::ProtoWireType::kLengthDelimited;
  }

  std::tuple<uint64_t, Status> GetVarInt() const {
    if (std::holds_alternative<protozero::ConstBytes>(data_)) {
      // The cursor currently points to the root proto message, which can't be a
      // VarInt field.
      PERFETTO_ELOG("Attempted to access root proto message as VarInt");
      return {0, Status::kAbort};
    }

    auto& field = std::get<protozero::Field>(data_);
    if (field.type() != protozero::proto_utils::ProtoWireType::kVarInt) {
      PERFETTO_ELOG(
          "Attempted to access proto field as VarInt, but actual wire type is "
          "%u",
          static_cast<uint32_t>(field.type()));
      return {0, Status::kAbort};
    }

    return {field.as_uint64(), Status::kOk};
  }

  std::tuple<protozero::ConstBytes, Status> GetBytes() const {
    if (std::holds_alternative<protozero::ConstBytes>(data_)) {
      return {std::get<protozero::ConstBytes>(data_), Status::kOk};
    }

    auto& field = std::get<protozero::Field>(data_);
    if (field.type() !=
        protozero::proto_utils::ProtoWireType::kLengthDelimited) {
      PERFETTO_ELOG(
          "Attempted to access proto field as length delimited but actual wire "
          "type is "
          "%u",
          static_cast<uint32_t>(field.type()));
      return {protozero::ConstBytes(), Status::kAbort};
    }

    return {field.as_bytes(), Status::kOk};
  }

 private:
  std::variant<protozero::ConstBytes, protozero::Field> data_;

  std::tuple<protozero::ConstBytes, Status> GetLengthDelimitedData() const {
    protozero::ConstBytes data;

    if (std::holds_alternative<protozero::Field>(data_)) {
      auto& field = std::get<protozero::Field>(data_);
      if (field.type() !=
          protozero::proto_utils::ProtoWireType::kLengthDelimited) {
        PERFETTO_ELOG(
            "Attempted to access proto field as LengthDelimited, but actual "
            "wire type is %u",
            static_cast<uint32_t>(field.type()));
        return {data, Status::kAbort};
      }
      data = field.as_bytes();
    } else {
      data = std::get<protozero::ConstBytes>(data_);
    }

    return {data, Status::kOk};
  }
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_RO_CURSOR_H_
