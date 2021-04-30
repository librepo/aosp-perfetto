/*
 * Copyright (C) 2021 The Android Open Source Project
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

#ifndef SRC_PROTOZERO_FILTERING_MESSAGE_FILTER_H_
#define SRC_PROTOZERO_FILTERING_MESSAGE_FILTER_H_

#include <stdint.h>

#include "perfetto/protozero/proto_utils.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/protozero/scattered_stream_writer.h"
#include "src/protozero/filtering/filter_bytecode_parser.h"
#include "src/protozero/filtering/message_tokenizer.h"

namespace protozero {

class MessageFilter {
 public:
  MessageFilter();
  ~MessageFilter();

  bool Load(const uint8_t* filter_data, size_t len);
  void Push(uint8_t octet);
  void Finish();

 private:
  void AppendVarInt(uint32_t field_id, uint64_t value) {
    uint8_t buffer[proto_utils::kMaxSimpleFieldEncodedSize];
    uint8_t* pos = buffer;
    pos = proto_utils::WriteVarInt(proto_utils::MakeTagVarInt(field_id), pos);
    pos = proto_utils::WriteVarInt(value, pos);
    out_.WriteBytes(buffer, static_cast<size_t>(pos - buffer));
  }

  template <typename INT_T /* uint32_t | uint64_t*/>
  void AppendFixed(uint32_t field_id, INT_T value) {
    uint8_t buffer[proto_utils::kMaxSimpleFieldEncodedSize];
    uint8_t* pos = buffer;
    pos = proto_utils::WriteVarInt(proto_utils::MakeTagFixed<INT_T>(field_id),
                                   pos);
    memcpy(pos, &value, sizeof(value));
    pos += sizeof(value);
    out_.WriteBytes(buffer, static_cast<size_t>(pos - buffer));
  }

  std::pair<uint8_t*, uint32_t> AppendLenDelim(uint32_t field_id,
                                               uint32_t len) {
    uint8_t buffer[proto_utils::kMaxSimpleFieldEncodedSize];
    uint8_t* pos = buffer;
    pos = proto_utils::WriteVarInt(
        proto_utils::MakeTagLengthDelimited(field_id), pos);
    out_.WriteBytes(buffer, static_cast<size_t>(pos - buffer));
    uint32_t len_size;
    if (PERFETTO_LIKELY(len < 128)) {
      len_size = 1;
    } else if (len < 16384) {
      len_size = 2;
    } else {
      len_size = proto_utils::kMessageLengthFieldSize;
    }
    return std::make_pair(out_.ReserveBytes(len_size), len_size);
  }

  struct StackState {
    uint32_t in_bytes = 0;
    uint32_t in_bytes_limit = 0;
    uint32_t eat_next_bytes = 0;
    uint64_t out_bytes_written_at_start = 0;

    uint32_t msg_index = 0;
    uint8_t* size_field = nullptr;
    uint32_t size_field_len = 0;
    FilterBytecodeParser::QueryResult field_filter{};
    std::string dbg;  // TODO removeme.
  };

  FilterBytecodeParser filter_;
  ScatteredHeapBuffer out_buf_;
  ScatteredStreamWriter out_;

  MessageTokenizer tokenizer_;
  std::vector<StackState> stack_;  // TODO populate this in ctor.
};

}  // namespace protozero

#endif  // SRC_PROTOZERO_FILTERING_MESSAGE_FILTER_H_
