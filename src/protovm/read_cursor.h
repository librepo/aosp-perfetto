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

#ifndef SRC_PROTOVM_READ_CURSOR_H_
#define SRC_PROTOVM_READ_CURSOR_H_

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

class ReadCursor {
 public:
  ReadCursor() {}
  explicit ReadCursor(protozero::ConstBytes data) : data_{data} {}

  Status EnterField(uint32_t field_id) {
    auto [data, status] = GetLengthDelimitedData();
    if (status != Status::OK) {
      return status;
    }

    protozero::ProtoDecoder decoder(data);

    for (auto field = decoder.ReadField(); field.valid();
         field = decoder.ReadField()) {
      if (field.id() == field_id) {
        data_ = field;
        return Status::OK;
      }
    }

    return Status::ERROR;
  }

  Status EnterRepeatedField(uint32_t field_id, uint32_t index) {
    auto [data, status] = GetLengthDelimitedData();
    if (status != Status::OK) {
      return status;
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
        return Status::OK;
      }

      ++current_index;
    }

    return Status::ERROR;
  }

  std::tuple<uint64_t, Status> GetVarIntValue() const {
    if (std::holds_alternative<protozero::ConstBytes>(data_)) {
      // The cursor currently points to the root proto message, which can't be a
      // VarInt field.
      PERFETTO_ELOG("attempted to access root proto message as VarInt");
      return {0, Status::LOGIC_ERROR};
    }

    auto field = std::get<protozero::Field>(data_);
    if (field.type() != protozero::proto_utils::ProtoWireType::kVarInt) {
      PERFETTO_ELOG(
          "attempted to access proto field as Varint, but actual wire type is "
          "%u",
          static_cast<uint32_t>(field.type()));
      return {0, Status::LOGIC_ERROR};
    }

    return {field.as_uint64(), Status::OK};
  }

 private:
  std::variant<protozero::ConstBytes, protozero::Field> data_;

  std::tuple<protozero::ConstBytes, Status> GetLengthDelimitedData() const {
    protozero::ConstBytes data;

    if (std::holds_alternative<protozero::Field>(data_)) {
      auto field = std::get<protozero::Field>(data_);
      if (field.type() !=
          protozero::proto_utils::ProtoWireType::kLengthDelimited) {
        PERFETTO_ELOG(
            "attempted to access proto field as LengthDelimited, but actual "
            "wire type is %u",
            static_cast<uint32_t>(field.type()));
        return {data, Status::LOGIC_ERROR};
      }
      data = field.as_bytes();
    } else {
      data = std::get<protozero::ConstBytes>(data_);
    }

    return {data, Status::OK};
  }
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_READ_CURSOR_H_
