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

#include <inttypes.h>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/protozero/packed_repeated_fields.h"
#include "perfetto/protozero/proto_utils.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/protozero/scattered_stream_writer.h"
#include "src/protozero/filtering/proto_filter.pbzero.h"

namespace protozero {

class MessageTokenizer {
 public:
  struct Token {
    inline bool valid() const { return field_id != 0; }

    uint32_t field_id;  // 0 == not valid.
    proto_utils::ProtoWireType type;

    // For kLengthDelimited, |value| represent the length of the payload.
    uint64_t value;
  };

  // If the type is kLengthDelimited, this returns after the last byte of the
  // length is pushed. The caller is expected to skip |length| bytes in that
  // case.
  Token Push(uint8_t octet);

 private:
  enum State {
    kFieldPreamble = 0,  // Parsing the varint for the field preamble.
    kVarIntValue,        // Parsing the varint value for the field payload.
    kFixedIntValue,      // Parsing the fixed32/64 value for the field payload.
    kLenDelimited,       // Parsing the length of the length-delimited field.

    // Error states:
    // kWroteReservedField,  // Tried to set a reserved field id.
    kInvalidFieldType,  // Encountered an invalid field type.
    kMessageTooBig,     // Size of the length delimited message was too big.
    kInvalidVarInt,     // VarInt larger than 64 bits.
  };

  State state_ = kFieldPreamble;
  uint32_t field_id_ = 0;
  uint64_t varint_ = 0;
  uint32_t varint_shift_ = 0;
  uint32_t fixed_int_shift_ = 0;
  uint32_t fixed_int_size_ = 0;
  uint64_t fixed_int_value_ = 0;
};

MessageTokenizer::Token MessageTokenizer::Push(uint8_t octet) {
  using protozero::proto_utils::ProtoWireType;

  // Parsing a fixed32/64 field is the only case where we don't have to do
  // any varint decoding. This is why this block is before the remaining switch
  // statement below (all the rest is a varint).
  if (state_ == kFixedIntValue) {
    PERFETTO_DCHECK(field_id_ != 0);
    PERFETTO_DCHECK(fixed_int_size_ == 32 || fixed_int_size_ == 64);
    fixed_int_value_ |= static_cast<uint64_t>(octet) << fixed_int_shift_;
    fixed_int_shift_ += 8;
    if (fixed_int_shift_ < fixed_int_size_)
      return Token{};  // Still parsing a fixed32/64.
    auto wire_type = fixed_int_size_ == 32 ? ProtoWireType::kFixed32
                                           : ProtoWireType::kFixed64;
    uint64_t fixed_int_value = fixed_int_value_;
    fixed_int_value_ = 0;
    fixed_int_shift_ = 0;
    fixed_int_size_ = 0;
    state_ = kFieldPreamble;
    return Token{field_id_, wire_type, fixed_int_value};
  }

  // At this point either we are: (i) parsing a field preamble; (ii) parsing a
  // varint field paylod; (iii) parsing the length of a length-delimited field.
  // In all cases, we need to decode a varint before proceeding.
  varint_ |= static_cast<uint64_t>(octet & 0x7F) << varint_shift_;
  if (octet & 0x80) {
    varint_shift_ += 7;
    if (PERFETTO_UNLIKELY(varint_shift_ >= 64)) {
      // Keep UBsan happy.
      varint_shift_ = 0;
      state_ = kInvalidVarInt;
    }
    return Token{};  // Still parsing a varint.
  }

  uint64_t varint = varint_;
  varint_ = 0;
  varint_shift_ = 0;

  switch (state_) {
    case kFieldPreamble: {
      auto field_type = static_cast<uint32_t>(varint & 7u);  // 7 = 0..0111
      field_id_ = static_cast<uint32_t>(varint >> 3);

      // The field type is legit, now check it's well formed and within
      // boundaries.
      if (field_type == static_cast<uint32_t>(ProtoWireType::kVarInt)) {
        state_ = kVarIntValue;
      } else if (field_type == static_cast<uint32_t>(ProtoWireType::kFixed32) ||
                 field_type == static_cast<uint32_t>(ProtoWireType::kFixed64)) {
        state_ = kFixedIntValue;
        fixed_int_shift_ = 0;
        fixed_int_value_ = 0;
        if (field_type == static_cast<uint32_t>(ProtoWireType::kFixed32)) {
          fixed_int_size_ = 32;
        } else {
          fixed_int_size_ = 64;
        }
      } else if (field_type ==
                 static_cast<uint32_t>(ProtoWireType::kLengthDelimited)) {
        state_ = kLenDelimited;
      } else {
        state_ = kInvalidFieldType;
      }
      return Token{};
    }

    case kVarIntValue: {
      // Return the varint field payload and go back to the next field.
      state_ = kFieldPreamble;
      return Token{field_id_, ProtoWireType::kVarInt, varint};
    }

    case kLenDelimited: {
      const auto payload_len = varint;
      if (payload_len > protozero::proto_utils::kMaxMessageLength) {
        state_ = kMessageTooBig;  // TODO here.
        return Token{};
      }
      state_ = kFieldPreamble;
      // At this point the caller is expected to consume the next |payload_len|
      // bytes.
      return Token{field_id_, ProtoWireType::kLengthDelimited, payload_len};
    }

    case kFixedIntValue:
      // Unreacheable because of the if before the switch.
      PERFETTO_DCHECK(false);

    case kInvalidFieldType:
    case kMessageTooBig:
    case kInvalidVarInt:
      // Persistent error states.
      return Token{};
  }  // switch(state_)
}

class ProtoFilterParser {
 public:
  struct QueryResult {
    bool allowed;  // Whether the field is allowed at all or no.

    // If |allowed|==true && |simple|==false, this tells the message index of
    // the nested field that should be used when recursing in the parser.
    uint32_t nested_msg_index;

    // If |allowed|==true, specifies if the field is of a simple type (varint,
    // fixed32/64, string or byte) or a nested field that needs recursion.
    bool simple_field() const { return nested_msg_index == kSimpleField; }
  };

  bool Load(const uint8_t* filter_data, size_t len);
  QueryResult Query(uint32_t msg_index, uint32_t field_id);

 private:
  static constexpr uint32_t kDirectlyIndexLimit = 128;
  static constexpr uint32_t kAllowed = 1u << 31u;
  static constexpr uint32_t kSimpleField = 0x7fffffff;

  std::vector<uint32_t> words_;

  // One entry for each message index stored in the filter. Maps each message
  // index to the offset in |words_| where the message filter starts.
  // message_offset_.size() == the max message id (-1) we can parse.
  std::vector<uint32_t> message_offset_;
};

bool ProtoFilterParser::Load(const uint8_t* filter_data, size_t len) {
  using ProtoFilter = protozero::pbzero::ProtoFilter;
  words_.clear();

  // First unpack the varints into a plain uint32 vector, so it's easy to
  // iterate through them.
  std::vector<uint32_t> bitstream;
  {
    pbzero::ProtoFilter::Decoder dec(filter_data, len);
    bool packed_parse_err = false;
    bitstream.reserve(len);  // An overestimation, but avoids reallocations.
    for (auto it = dec.bitstream(&packed_parse_err); it; ++it)
      bitstream.emplace_back(*it);
    if (packed_parse_err)
      return false;
  }

  // Temporay storage for each message.
  std::vector<uint32_t> direct_indexed_fields;
  std::vector<uint32_t> ranges;

  auto add_directly_indexed_field = [&](uint32_t field_id, uint32_t msg_id) {
    PERFETTO_DCHECK(field_id > 0 && field_id < kDirectlyIndexLimit);
    direct_indexed_fields.resize(
        std::max(direct_indexed_fields.size(), static_cast<size_t>(field_id)));
    direct_indexed_fields[field_id] = kAllowed | msg_id;
  };

  auto add_range = [&](uint32_t id_start, uint32_t id_end, uint32_t msg_id) {
    PERFETTO_DCHECK(id_end > id_start);
    PERFETTO_DCHECK(id_start > kDirectlyIndexLimit);
    ranges.emplace_back(id_start);
    ranges.emplace_back(id_end);
    ranges.emplace_back(kAllowed | msg_id);
  };

  for (size_t i = 0; i < bitstream.size(); ++i) {
    const uint32_t word = bitstream[i];
    const bool has_next_word = i < bitstream.size() - 1;
    const uint32_t next_word = has_next_word ? bitstream[i + 1] : 0;
    const uint32_t opcode = word & 0x7u;
    const uint32_t field_id = word >> 3;
    uint32_t range_size = 1;
    uint32_t range_msg_id = 0;

    if (opcode == ProtoFilter::FILTER_OPCODE_SIMPLE_FIELD ||
        opcode == ProtoFilter::FILTER_OPCODE_NESTED_FIELD) {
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
          PERFETTO_DLOG("Bitstream error @ word %zu: unterminated nested field",
                        i);
          return false;
        }
        msg_id = next_word;
      }

      if (field_id < kDirectlyIndexLimit) {
        add_directly_indexed_field(field_id, msg_id);
      } else {
        add_range(field_id, field_id + 1, msg_id);
      }
    } else if (opcode == ProtoFilter::FILTER_OPCODE_SIMPLE_FIELD_RANGE) {
      if (!has_next_word) {
        PERFETTO_DLOG("Bitstream error @ word %zu: unterminated range", i);
        return false;
      }
      const uint32_t range_end = field_id + range_size;  // STL-style, excl.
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
      PERFETTO_DLOG("Bitstream error @ word %zu: invalid opcode (%x)", i, word);
      return false;
    }
  }  // (for word in bitstream).
  return true;
}

ProtoFilterParser::QueryResult ProtoFilterParser::Query(uint32_t msg_index,
                                                        uint32_t field_id) {
  ProtoFilterParser::QueryResult res{false, 0u};
  if (msg_index >= message_offset_.size())
    return res;
  const uint32_t* word = &message_offset_[msg_index];
  const uint32_t* const end = message_offset_.data() + message_offset_.size();
  PERFETTO_DCHECK(end > word);
  const uint32_t num_directly_indexed = *(word++);
  PERFETTO_DCHECK(num_directly_indexed < kDirectlyIndexLimit);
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

class ProtoFilter {
 public:
  bool Load(const uint8_t* filter_data, size_t len);
  void Push(uint8_t octet);
  bool IsFieldAllowed(uint32_t field_id);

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

  struct CheckFieldResult {
    enum Action { kDisallow = 0, kAllowSimple, kAllowNested };
    Action action;
    uint32_t nested_msg_index;  // Only for kAllowNested.
  };

  struct StackState {
    uint32_t in_bytes = 0;
    uint32_t in_bytes_limit = 0;
    uint32_t eat_next_bytes = 0;
    uint64_t out_bytes_written_at_start = 0;

    uint32_t msg_index = 0;
    uint8_t* size_field = nullptr;
    uint32_t size_field_len = 0;
    CheckFieldResult field_filter{};
  };

  CheckFieldResult CheckField(uint32_t field_id, const StackState&);
  void PushInternal(uint8_t octet, StackState*);
  ScatteredStreamWriter out_;

  std::vector<uint32_t> filter_data_;
  std::vector<uint32_t> indexes_;

  MessageTokenizer tokenizer_;
  std::vector<StackState> stack_;  // TODO populate this in ctor.
  uint32_t cur_msg_id_ = 0;
};

void ProtoFilter::Push(uint8_t octet) {
  PERFETTO_DCHECK(!stack_.empty());

  auto& state = stack_.back();
  StackState next_state{};
  bool push_next_state = false;

  if (state.eat_next_bytes > 0) {
    // This is the case where the previous tokenizer_.Push() call returned a
    // length delimited message which is NOT a submessage (a string or a bytes
    // field). We just want to consume it, and pass it through in output
    // if allowed.
    --state.eat_next_bytes;
    if (state.field_filter.action == CheckFieldResult::kAllowSimple) {
      out_.WriteByte(octet);
      state.out_bytes++;
    }
  } else {
    MessageTokenizer::Token token = tokenizer_.Push(octet);
    // |token| not being valid() is expected in most cases. E.g. when pushing
    // a varint field, only the last byte yields a token, all the intermediate
    // ones are no-ops (they just increment the internal tokenizer state).
    if (token.valid()) {
      state.field_filter = CheckField(token.field_id, state);
      auto& filter = state.field_filter;
      switch (token.type) {
        case proto_utils::ProtoWireType::kVarInt:
          if (filter.action == CheckFieldResult::kAllowSimple)
            AppendVarInt(token.field_id, token.value);
          break;
        case proto_utils::ProtoWireType::kFixed32:
          if (filter.action == CheckFieldResult::kAllowSimple)
            AppendFixed32(token.field_id, static_cast<uint32_t>(token.value));
          break;
        case proto_utils::ProtoWireType::kFixed64:
          if (filter.action == CheckFieldResult::kAllowSimple)
            AppendFixed64(token.field_id, token.value);
          break;
        case proto_utils::ProtoWireType::kLengthDelimited:
          // Here we have three cases:
          // A. This is a string/bytes field (kAllowSimple or kDisallow): we
          //    just want to consume the next bytes, eventually pushing them
          //    in output if kAllowSimple.
          // B. This is a nested submessage. In this case we want to recurse and
          //    push a new state on the stack.
          // Note that we can't tell the difference between a
          // "non-allowed string" and a "non-allowed submessage". But it doesn't
          // matter because in both cases we just want to skip the next N bytes
          // (N = length of the field).
          const uint32_t submessage_len = static_cast<uint32_t>(token.value);
          if (filter.action == CheckFieldResult::kAllowNested) {
            // length_value == 0 is the edge cases where a messagge has an empty
            // (but present) submessage of 0 length. In this case, if allowed,
            // we don't want to push any further state (doing so would desync
            // the FSM).
            if (submessage_len > 0) {
              // At this point |submessage_len| is only an upper bound. The
              // resulting nested message can be <= the one in input, as only
              // some of its fields might be allowed. This will be updated when
              // popping from |stack_|.
              auto pramble = AppendLenDelim(token.field_id, submessage_len);

              push_next_state = true;
              next_state.msg_index = filter.nested_msg_index;
              next_state.in_bytes_limit = submessage_len;
              next_state.size_field = pramble.first;
              next_state.size_field_len = pramble.second;
              next_state.out_bytes_written_at_start = out_.written();
              // TODO check malformed in_bytes_limit - in_bytes left
            }
          } else {
            // A string or bytes field.
            state.eat_next_bytes = submessage_len;
            if (filter.action == CheckFieldResult::kAllowSimple) {
              AppendLenDelim(token.field_id, submessage_len);
              // uint8_t preamble[20];
              // uint8_t* wptr = &preamble[0];
              // wptr =
              // proto_utils::WriteVarInt(proto_utils::MakeTagLengthDelimited(token.field_id),
              // wptr); wptr = proto_utils::WriteVarInt(token.length_value,
              // wptr);
              // TODO append actual bytes.
            }
          }
          break;
      }  // switch(type)
    }    // if (token.valid)
  }      // if (eat_next_bytes == 0)

  ++state.in_bytes;
  if (state.in_bytes_limit > 0 && state.in_bytes >= state.in_bytes_limit) {
    PERFETTO_CHECK(stack_.size() > 1);

    // TODO DCHECK / sanity that tokenizer_ is quiescent.
    // PERFETTO_DCHECK(!push_next_state);  // TODO not really a dcheck.
    PERFETTO_DCHECK(state.in_bytes == state.in_bytes_limit);
    const uint32_t cur_msg_bytes = static_cast<uint32_t>(
        out_.written() - state.out_bytes_written_at_start);
    // TODO what if out_bytes > the original length? sanity check.

    // TODO reimplement with checks. also redundant.
    PERFETTO_CHECK(cur_msg_bytes < (1u << (state.size_field_len * 7)));
    proto_utils::WriteRedundantVarInt(cur_msg_bytes, state.size_field,
                                      state.size_field_len);

    stack_.pop_back();
    std::move(state);                  // state is invalid after this point;
    PERFETTO_DCHECK(!stack_.empty());  // TODO sanitize.
  } else if (push_next_state) {
    stack_.emplace_back(std::move(next_state));
    std::move(state);  // invalid at this point.
  }

  // TODO add option to log fields used.
}

ProtoFilter::CheckFieldResult ProtoFilter::CheckField(uint32_t field_id,
                                                      const StackState& state) {
  // TODO how do we enforce this?
  // Explain why this can't be a hashtable (big ranges) and why a sorted map
  // would likely be slower.
  PERFETTO_DCHECK(state.msg_index < indexes_.size());
  uint32_t off = indexes_[state.msg_index];
  PERFETTO_DCHECK(off < filter_data_.size());
  uint32_t range_start = 0;
  for (const uint32_t* it = &filter_data_[off];; it++) {
    const uint32_t word = *it;
    const uint32_t opcode = word & 0x7u;
    const uint32_t value = word >> 3;

    if (opcode == kEndOfFields)
      break;

    if (opcode == kSimpleField) {
      if (value == field_id)
        return {CheckFieldResult::kAllowSimple, 0};
      break;
    }

    if (opcode == kSimpleFieldRangeStart) {
      range_start = value;
      break;
    }

    // TODO why RangeLen has a opcode but not msg idx?
    if (opcode == kSimpleFieldRangeLen) {
      const uint32_t range_end = range_start + value;
      if (field_id >= range_start && field_id < range_end)
        return {CheckFieldResult::kAllowSimple, 0};
      break;
    }

    if (opcode == kNestedField) {
      const uint32_t msg_idx = *(++it);
      if (field_id == value)
        return {CheckFieldResult::kAllowNested, msg_idx};
      break;
    }

    PERFETTO_DLOG("Invalid word 0x%" PRIx32 " in filter stream", word);
  }
  return {CheckFieldResult::kDisallow, 0};
}

}  // namespace protozero
