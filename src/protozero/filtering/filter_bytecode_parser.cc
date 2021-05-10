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

#include "src/protozero/filtering/filter_bytecode_parser.h"

#include "perfetto/base/logging.h"
#include "perfetto/protozero/packed_repeated_fields.h"
#include "perfetto/protozero/proto_utils.h"

#include "src/protozero/filtering/proto_filter.pbzero.h"

namespace protozero {

void FilterBytecodeParser::Reset() {
  *this = FilterBytecodeParser();
}

bool FilterBytecodeParser::Load(const void* filter_data, size_t len) {
  Reset();
  bool res = LoadInternal(reinterpret_cast<const uint8_t*>(filter_data), len);
  // If load fails, don't leave the parser in a half broken state.
  if (!res)
    Reset();
  return res;
}

bool FilterBytecodeParser::LoadInternal(const uint8_t* filter_data,
                                        size_t len) {
  using ProtoFilter = protozero::pbzero::ProtoFilter;
  // First unpack the varints into a plain uint32 vector, so it's easy to
  // iterate through them.
  std::vector<uint32_t> bytecode;
  {
    pbzero::ProtoFilter::Decoder dec(filter_data, len);
    bool packed_parse_err = false;
    bytecode.reserve(len);  // An overestimation, but avoids reallocations.
    for (auto it = dec.bytecode(&packed_parse_err); it; ++it)
      bytecode.emplace_back(*it);
    if (packed_parse_err)
      return false;
  }

  // Temporay storage for each message.
  std::vector<uint32_t> direct_indexed_fields;
  std::vector<uint32_t> ranges;
  uint32_t max_msg_index = 0;

  auto add_directly_indexed_field = [&](uint32_t field_id, uint32_t msg_id) {
    PERFETTO_DCHECK(field_id > 0 && field_id < kDirectlyIndexLimit);
    direct_indexed_fields.resize(std::max(direct_indexed_fields.size(),
                                          static_cast<size_t>(field_id) + 1));
    direct_indexed_fields[field_id] = kAllowed | msg_id;
  };

  auto add_range = [&](uint32_t id_start, uint32_t id_end, uint32_t msg_id) {
    PERFETTO_DCHECK(id_end > id_start);
    PERFETTO_DCHECK(id_start >= kDirectlyIndexLimit);
    ranges.emplace_back(id_start);
    ranges.emplace_back(id_end);
    ranges.emplace_back(kAllowed | msg_id);
  };

  for (size_t i = 0; i < bytecode.size(); ++i) {
    const uint32_t word = bytecode[i];
    const bool has_next_word = i < bytecode.size() - 1;
    const uint32_t opcode = word & 0x7u;
    const uint32_t field_id = word >> 3;

    if (opcode == ProtoFilter::FILTER_OPCODE_SIMPLE_FIELD ||
        opcode == ProtoFilter::FILTER_OPCODE_NESTED_FIELD) {
      if (field_id == 0) {
        PERFETTO_DLOG("bytecode error @ word %zu, invalid field id (0)", i);
        return false;
      }

      // Field words are organized as follow:
      // MSB: 1 if allowed, 0 if not allowed.
      // Remaining bits:
      //   Message index in the case of nested (non-simple) messages.
      //   0xf..f in the case of simple messages.
      uint32_t msg_id;
      if (opcode == ProtoFilter::FILTER_OPCODE_SIMPLE_FIELD) {
        msg_id = kSimpleField;
      } else {
        // The next word in the bistream contains the message index.
        if (!has_next_word) {
          PERFETTO_DLOG("bytecode error @ word %zu: unterminated nested field",
                        i);
          return false;
        }
        msg_id = bytecode[++i];
        max_msg_index = std::max(max_msg_index, msg_id);
      }

      if (field_id < kDirectlyIndexLimit) {
        add_directly_indexed_field(field_id, msg_id);
      } else {
        add_range(field_id, field_id + 1, msg_id);
      }
    } else if (opcode == ProtoFilter::FILTER_OPCODE_SIMPLE_FIELD_RANGE) {
      if (!has_next_word) {
        PERFETTO_DLOG("bytecode error @ word %zu: unterminated range", i);
        return false;
      }
      const uint32_t range_len = bytecode[++i];
      const uint32_t range_end = field_id + range_len;  // STL-style, excl.
      uint32_t id = field_id;
      for (; id < range_end && id < kDirectlyIndexLimit; ++id)
        add_directly_indexed_field(id, kAllowed | kSimpleField);
      PERFETTO_DCHECK(id >= kDirectlyIndexLimit || id == range_end);
      if (id < range_end)
        add_range(id, range_end, kSimpleField);
    } else if (opcode == ProtoFilter::FILTER_OPCODE_END_OF_MESSAGE) {
      message_offset_.emplace_back(static_cast<uint32_t>(words_.size()));
      words_.emplace_back(static_cast<uint32_t>(direct_indexed_fields.size()));
      words_.insert(words_.end(), direct_indexed_fields.begin(),
                    direct_indexed_fields.end());
      words_.insert(words_.end(), ranges.begin(), ranges.end());
      words_.emplace_back(0);  // EOF.
      direct_indexed_fields.clear();
      ranges.clear();
    } else {
      PERFETTO_DLOG("bytecode error @ word %zu: invalid opcode (%x)", i, word);
      return false;
    }
  }  // (for word in bytecode).

  if (max_msg_index > 0 && max_msg_index >= message_offset_.size()) {
    PERFETTO_DLOG(
        "bytecode error: a message index (%u) is out of range "
        "(num_messages=%zu)",
        max_msg_index, message_offset_.size());
    return false;
  }
  return true;
}

FilterBytecodeParser::QueryResult FilterBytecodeParser::Query(
    uint32_t msg_index,
    uint32_t field_id) {
  FilterBytecodeParser::QueryResult res{false, 0u};
  if (msg_index >= message_offset_.size())
    return res;
  const uint32_t start_offset = message_offset_[msg_index];
  PERFETTO_DCHECK(start_offset < words_.size() - 1);  // -1 because of EOF.
  const uint32_t* word = &words_[start_offset];
  const uint32_t* const end = words_.data() + words_.size();
  PERFETTO_DCHECK(end > word);
  const uint32_t num_directly_indexed = *(word++);
  PERFETTO_DCHECK(num_directly_indexed <= kDirectlyIndexLimit);
  PERFETTO_DCHECK(word + num_directly_indexed <= end);
  uint32_t field_state = 0;
  if (field_id < num_directly_indexed) {
    field_state = word[field_id];
  } else {
    // TODO bounds here.
    for (word = word + num_directly_indexed; word + 2 < end && *word;) {
      const uint32_t range_start = *(word++);
      const uint32_t range_end = *(word++);
      const uint32_t range_state = *(word++);
      if (field_id >= range_start && field_id < range_end) {
        field_state = range_state;
        break;
      }
    }  // for (word in ranges)
  }

  res.allowed = field_state & kAllowed;
  res.nested_msg_index = field_state & ~kAllowed;
  PERFETTO_DCHECK(res.simple_field() ||
                  res.nested_msg_index < message_offset_.size());
  return res;
}

}  // namespace protozero
