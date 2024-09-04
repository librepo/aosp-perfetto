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

#ifndef SRC_PROTOVM_READCURSOR_H_
#define SRC_PROTOVM_READCURSOR_H_

#include <cstdint>
#include <optional>
#include <variant>

#include "perfetto/protozero/field.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/proto_utils.h"

namespace perfetto {
namespace protovm {

class ReadCursor {
 public:
  ReadCursor() {}
  explicit ReadCursor(protozero::ConstBytes data) : data_{data} {}

  bool EnterField(uint32_t field_id) {
    protozero::ConstBytes data;

    if (std::holds_alternative<protozero::Field>(data_)) {
      auto field = std::get<protozero::Field>(data_);
      if (field.type() !=
          protozero::proto_utils::ProtoWireType::kLengthDelimited) {
        return false;  // TODO: abort!
      }
      data = field.as_bytes();
    } else {
      data = std::get<protozero::ConstBytes>(data_);
    }

    protozero::ProtoDecoder decoder(data);

    for (auto field = decoder.ReadField(); field.valid();
         field = decoder.ReadField()) {
      if (field.id() == field_id) {
        data_ = field;
        return true;
      }
    }

    return false;
  }

  bool EnterRepeatedField(uint32_t field_id, uint32_t index) {
    protozero::ConstBytes data;

    if (std::holds_alternative<protozero::Field>(data_)) {
      auto field = std::get<protozero::Field>(data_);
      if (field.type() !=
          protozero::proto_utils::ProtoWireType::kLengthDelimited) {
        return false;  // TODO: abort!
      }
      data = field.as_bytes();
    } else {
      data = std::get<protozero::ConstBytes>(data_);
    }

    protozero::ProtoDecoder decoder(data);

    uint32_t current_index = 0;

    for (auto field = decoder.ReadField(); field.valid();
         field = decoder.ReadField()) {
      if (field.id() != field_id) {
        continue;
      }

      if (current_index == index) {
        data_ = field.as_bytes();
        return true;
      }

      ++current_index;
    }

    return false;
  }

  std::optional<uint64_t> GetVarIntValue() const {
    if (std::holds_alternative<protozero::ConstBytes>(data_)) {
      // protozero::ConstBytes means we currently point to the root proto
      // message, which can't be a VarInt field.
      return std::nullopt;  // TODO: abort
    }

    auto field = std::get<protozero::Field>(data_);
    if (field.type() != protozero::proto_utils::ProtoWireType::kVarInt) {
      return std::nullopt;  // TODO: abort
    }

    return field.as_uint64();
  }

 private:
  std::variant<protozero::ConstBytes, protozero::Field> data_;
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_READCURSOR_H_
