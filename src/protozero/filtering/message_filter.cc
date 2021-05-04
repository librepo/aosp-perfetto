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

#include "src/protozero/filtering/message_filter.h"

#include "perfetto/base/logging.h"

namespace protozero {

namespace {

// Inline helpers to append proto fields in output. They are the equivalent of
// the protozero::Message::AppendXXX() fields but don't require building and
// maintaining a full protozero message.
inline void AppendVarInt(uint32_t field_id,
                         uint64_t value,
                         ScatteredStreamWriter* ssw) {
  uint8_t buffer[proto_utils::kMaxSimpleFieldEncodedSize];
  uint8_t* pos = buffer;
  pos = proto_utils::WriteVarInt(proto_utils::MakeTagVarInt(field_id), pos);
  pos = proto_utils::WriteVarInt(value, pos);
  ssw->WriteBytes(buffer, static_cast<size_t>(pos - buffer));
}

// For fixed32 / fixed64.
template <typename INT_T /* uint32_t | uint64_t*/>
inline void AppendFixed(uint32_t field_id,
                        INT_T value,
                        ScatteredStreamWriter* ssw) {
  uint8_t buffer[proto_utils::kMaxSimpleFieldEncodedSize];
  uint8_t* pos = buffer;
  pos =
      proto_utils::WriteVarInt(proto_utils::MakeTagFixed<INT_T>(field_id), pos);
  memcpy(pos, &value, sizeof(value));
  pos += sizeof(value);
  ssw->WriteBytes(buffer, static_cast<size_t>(pos - buffer));
}

// For length-delimited (string, bytes) fields. Note: this function appends only
// the proto preamble and the varint field that states the length of the payload
// not the payload itself.
// In the case of submessages, the caller needs to re-write the length at the
// end in the in the returned memory area.
// The problem here is that, because of filtering, the length of a submessage
// might be != original length. The assumption here is that the length can only
// decrease, not increase, so the original length is used as an upper-bound.
// Returns a pair with: (1) the pointer where the final length should be written
// into, (2) the length of the size field.
// The caller must write a redundant varint to match the original size (i.e.
// needs to use WriteRedundantVarInt()).
inline std::pair<uint8_t*, uint32_t>
AppendLenDelim(uint32_t field_id, uint32_t len, ScatteredStreamWriter* ssw) {
  uint8_t buffer[proto_utils::kMaxSimpleFieldEncodedSize];
  uint8_t* pos = buffer;
  pos = proto_utils::WriteVarInt(proto_utils::MakeTagLengthDelimited(field_id),
                                 pos);
  const uint32_t len_off = static_cast<uint32_t>(pos - buffer);
  pos = proto_utils::WriteVarInt(len, pos);
  const uint32_t tag_and_len_size = static_cast<uint32_t>(pos - buffer);
  uint8_t* dst = ssw->ReserveBytes(tag_and_len_size);
  memcpy(dst, buffer, tag_and_len_size);
  return std::make_pair(dst + len_off, tag_and_len_size - len_off);
}
}  // namespace

MessageFilter::MessageFilter() : out_(&out_buf_) {
  out_buf_.set_writer(&out_);
  // Push a state on the stack for the implicit root message.
  stack_.emplace_back();
}

MessageFilter::~MessageFilter() = default;

bool MessageFilter::LoadFilterBytecode(const uint8_t* filter_data, size_t len) {
  return filter_.Load(filter_data, len);
}

std::vector<MessageFilter::OutputSlice> MessageFilter::Finish() {
  auto out_slices = std::move(out_buf_).TakeSlices();
  std::vector<MessageFilter::OutputSlice> res;
  res.reserve(out_slices.size());
  for (auto& s : out_slices) {
    const size_t used_bytes = s.used_bytes();
    res.emplace_back(std::move(s).TakeBuffer(), used_bytes);
  }
  return res;

  // out_buf_.AdjustUsedSizeOfCurrentSlice();
  // PERFETTO_LOG("Finish: %zu DNS. Stack: %zu, idle: %d",
  //              out_buf_.StitchSlices().size(), stack_.size(),
  //              tokenizer_.idle());  // DNS
}

void MessageFilter::Update(const uint8_t* data, size_t len) {
  for (size_t i = 0; i < len; ++i)
    Push(data[i]);
}

void MessageFilter::Push(uint8_t octet) {
  PERFETTO_DCHECK(!stack_.empty());

  auto* state = &stack_.back();
  StackState next_state{};
  bool push_next_state = false;

  if (state->eat_next_bytes > 0) {
    // This is the case where the previous tokenizer_.Push() call returned a
    // length delimited message which is NOT a submessage (a string or a bytes
    // field). We just want to consume it, and pass it through in output
    // if the field was allowed.
    --state->eat_next_bytes;
    if (state->passthrough_next_bytes) {
      out_.WriteByte(octet);
    }
  } else {
    MessageTokenizer::Token token = tokenizer_.Push(octet);
    // |token| will not be valid() in most cases and this is WAI. When pushing
    // a varint field, only the last byte yields a token, all the other bytes
    // return no-ops (they just increment the internal tokenizer state).
    if (token.valid()) {
      // PERFETTO_DLOG("(%4llu) %*s #%zu [%u/%u] %u\t\t\ttype=%u (%llx)",out_.written(),
      // int(stack_.size() - 1) * 2 ,  "", stack_.size(), state->in_bytes,
      // state->in_bytes_limit, token.field_id, token.type,
      // token.value);
      auto filter = filter_.Query(state->msg_index, token.field_id);
      switch (token.type) {
        case proto_utils::ProtoWireType::kVarInt:
          if (filter.allowed && filter.simple_field())
            AppendVarInt(token.field_id, token.value, &out_);
          break;
        case proto_utils::ProtoWireType::kFixed32:
          if (filter.allowed && filter.simple_field())
            AppendFixed(token.field_id, static_cast<uint32_t>(token.value),
                        &out_);
          break;
        case proto_utils::ProtoWireType::kFixed64:
          if (filter.allowed && filter.simple_field())
            AppendFixed(token.field_id, static_cast<uint64_t>(token.value),
                        &out_);
          break;
        case proto_utils::ProtoWireType::kLengthDelimited:
          // Here we have three cases:
          // A. A simple string/bytes field: we just want to consume the next
          //    bytes (the string payload), optionally passing them through in
          //    output if the field is allowed.
          // B. This is a nested submessage. In this case we want to recurse and
          //    push a new state on the stack.
          // Note that we can't tell the difference between a
          // "non-allowed string" and a "non-allowed submessage". But it doesn't
          // matter because in both cases we just want to skip the next N bytes.
          const auto submessage_len = static_cast<uint32_t>(token.value);
          if (filter.allowed && !filter.simple_field()) {
            // submessage_len == 0 is the edge case of a messagge with a 0-len
            // (but present) submessage. In this case, if allowed, we don't want
            // to push any further state (doing so would desync the FSM) but we
            // still want to emit it.
            // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
            // TODO support this. The code does the opposite of what the
            // comment says. DNS.
            PERFETTO_DCHECK(submessage_len > 0);  // DNS
            if (submessage_len > 0) {
              // At this point |submessage_len| is only an upper bound. The
              // final message written in output can be <= the one in input,
              // only some of its fields might be allowed (also remember that
              // this class implicitly removes redundancy varint encoding of
              // len-delimited field lengths). The final length varint (the
              // return value of AppendLenDelim()) will be filled when popping
              // from |stack_|.
              auto size_field =
                  AppendLenDelim(token.field_id, submessage_len, &out_);
              push_next_state = true;
              next_state.field_id = token.field_id;
              next_state.msg_index = filter.nested_msg_index;
              next_state.in_bytes_limit = submessage_len;
              next_state.size_field = size_field.first;
              next_state.size_field_len = size_field.second;
              next_state.out_bytes_written_at_start = out_.written();
              // PERFETTO_DLOG(
              //     "Push id=%u, idx=%u, len=%u, sz=%u, wr=%llu, av=%zu",
              //     token.field_id, next_state.msg_index, submessage_len,
              //     next_state.size_field_len, out_.written(),
              //     out_.bytes_available());  // DNS
              // TODO check malformed in_bytes_limit - in_bytes left
            }
          } else {
            // A string or bytes field.
            state->eat_next_bytes = submessage_len;
            state->passthrough_next_bytes = filter.allowed;
            if (filter.allowed)
              AppendLenDelim(token.field_id, submessage_len, &out_);
          }
          break;
      }  // switch(type)

      if (PERFETTO_UNLIKELY(track_field_usage_)) {
        IncrementCurrentFieldUsage(token.field_id);  // Slowpath.
      }
    }  // if (token.valid)
  }    // if (eat_next_bytes == 0)

  ++state->in_bytes;
  while (state->in_bytes_limit > 0 &&
         state->in_bytes >= state->in_bytes_limit) {
    // PERFETTO_CHECK(stack_.size() > 1);
    // TODO DCHECK / sanity that tokenizer_ is quiescent.
    // PERFETTO_DCHECK(!push_next_state);  // TODO not really a dcheck.
    // PERFETTO_DLOG("%u %u", state->in_bytes, state->in_bytes_limit);  // DNS
    PERFETTO_DCHECK(state->in_bytes == state->in_bytes_limit);
    const uint32_t cur_msg_bytes = static_cast<uint32_t>(
        out_.written() - state->out_bytes_written_at_start);
    // TODO what if out_bytes > the original length? sanity check.

    // TODO reimplement with checks. also redundant.
    // PERFETTO_DLOG("pop. stack:%zu. idx=%u.  %u < len %u. wr=%llu - %llu",
    //               stack_.size(), state->msg_index, cur_msg_bytes,
    //               state->size_field_len, state->out_bytes_written_at_start,
    //               out_.written());  // DNS
    // PERFETTO_CHECK(cur_msg_bytes < (1u << (state->size_field_len * 7)));
    proto_utils::WriteRedundantVarInt(cur_msg_bytes, state->size_field,
                                      state->size_field_len);

    const uint32_t in_bytes = state->in_bytes;
    stack_.pop_back();
    PERFETTO_DCHECK(!stack_.empty());  // TODO sanitize.
    state = &stack_.back();
    state->in_bytes += in_bytes;
  }
  if (push_next_state) {
    stack_.emplace_back(std::move(next_state));
    state = &stack_.back();
  }
}

void MessageFilter::IncrementCurrentFieldUsage(uint32_t field_id) {
  // Slowpath. Used mainly in offline tools and tests to workout used fields in
  // a proto.
  PERFETTO_DCHECK(track_field_usage_);

  // Field path contains a concatenation of varints, one for each nesting level.
  // e.g. y in message Root { Sub x = 2; }; message Sub { SubSub y = 7; }
  // is encoded as [varint(2) + varint(7)].
  // We use varint to take the most out of SSO (small string opt). In most cases
  // the path will fit in the on-stack 22 bytes, requiring no heap.
  std::string field_path;

  auto append_field_id = [&field_path](uint32_t id) {
    uint8_t buf[10];
    uint8_t* end = proto_utils::WriteVarInt(id, buf);
    field_path.append(reinterpret_cast<char*>(buf),
                      static_cast<size_t>(end - buf));
  };

  // Append all the ancestors IDs from the state stack.
  // The first entry of the stack has always ID 0 and we skip it (we don't know
  // the ID of the root message itself).
  PERFETTO_DCHECK(!stack_.empty() && stack_[0].field_id == 0);
  for (size_t i = 1; i < stack_.size(); ++i)
    append_field_id(stack_[i].field_id);
  // Append the id of the field in the current message.
  append_field_id(field_id);
  ++field_usage_[field_path];
}

}  // namespace protozero
