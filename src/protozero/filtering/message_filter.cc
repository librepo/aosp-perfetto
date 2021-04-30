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

MessageFilter::MessageFilter() : out_(&out_buf_) {
  out_buf_.set_writer(&out_);
  // Create the state for the root message.
  stack_.emplace_back();
}

MessageFilter::~MessageFilter() = default;

bool MessageFilter::Load(const uint8_t* filter_data, size_t len) {
  return filter_.Load(filter_data, len);
}

void MessageFilter::Finish() {
  out_buf_.AdjustUsedSizeOfCurrentSlice();
  PERFETTO_LOG("Finish: %zu DNS. Stack: %zu, idle: %d",
               out_buf_.StitchSlices().size(), stack_.size(),
               tokenizer_.idle());  // DNS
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
    // if allowed.
    --state->eat_next_bytes;
    if (state->field_filter.allowed) {
      PERFETTO_DCHECK(state->field_filter.simple_field());
      out_.WriteByte(octet);
    }
  } else {
    MessageTokenizer::Token token = tokenizer_.Push(octet);
    // |token| not being valid() is expected in most cases. E.g. when pushing
    // a varint field, only the last byte yields a token, all the intermediate
    // ones are no-ops (they just increment the internal tokenizer state).
    if (token.valid()) {
      PERFETTO_DLOG("%*s #%zu [%u/%u] %s.%u\t\t\ttype=%u (%llu)", int(stack_.size() - 1) * 2 ,"", stack_.size(), state->in_bytes, state->in_bytes_limit, state->dbg.c_str(), token.field_id, token.type, token.value);
      state->field_filter = filter_.Query(state->msg_index, token.field_id);
      auto& filter = state->field_filter;
      switch (token.type) {
        case proto_utils::ProtoWireType::kVarInt:
          if (filter.allowed && filter.simple_field())
            AppendVarInt(token.field_id, token.value);
          break;
        case proto_utils::ProtoWireType::kFixed32:
          if (filter.allowed && filter.simple_field())
            AppendFixed(token.field_id, static_cast<uint32_t>(token.value));
          break;
        case proto_utils::ProtoWireType::kFixed64:
          if (filter.allowed && filter.simple_field())
            AppendFixed(token.field_id, static_cast<uint64_t>(token.value));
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
          if (filter.allowed && !filter.simple_field()) {
            // length_value == 0 is the edge cases where a messagge has an empty
            // (but present) submessage of 0 length. In this case, if allowed,
            // we don't want to push any further state (doing so would desync
            // the FSM).
            if (submessage_len > 0) {
              // At this point |submessage_len| is only an upper bound. The
              // resulting nested message can be <= the one in input, as only
              // some of its fields might be allowed. This will be updated when
              // popping from |stack_|.
              auto preamble = AppendLenDelim(token.field_id, submessage_len);

              push_next_state = true;
              next_state.msg_index = filter.nested_msg_index;
              next_state.in_bytes_limit = submessage_len;
              next_state.size_field = preamble.first;
              next_state.size_field_len = preamble.second;
              next_state.out_bytes_written_at_start = out_.written();
              next_state.dbg = state->dbg + "." + std::to_string(token.field_id);
              PERFETTO_DLOG("Push id=%u, idx=%u, len=%u, sz=%u, wr=%llu, av=%zu", token.field_id, next_state.msg_index, submessage_len, next_state.size_field_len, out_.written(), out_.bytes_available());  // DNS
              // TODO check malformed in_bytes_limit - in_bytes left
            }
          } else {
            // A string or bytes field.
            state->eat_next_bytes = submessage_len;
            if (filter.allowed) {
              AppendLenDelim(token.field_id, submessage_len);
            }
          }
          break;
      }  // switch(type)
    }    // if (token.valid)
  }      // if (eat_next_bytes == 0)

  ++state->in_bytes;
  while (state->in_bytes_limit > 0 && state->in_bytes >= state->in_bytes_limit) {
    // PERFETTO_CHECK(stack_.size() > 1);

    // TODO DCHECK / sanity that tokenizer_ is quiescent.
    // PERFETTO_DCHECK(!push_next_state);  // TODO not really a dcheck.
    PERFETTO_DLOG("%u %u",state->in_bytes, state->in_bytes_limit);  // DNS
    PERFETTO_DCHECK(state->in_bytes == state->in_bytes_limit);
    const uint32_t cur_msg_bytes = static_cast<uint32_t>(
        out_.written() - state->out_bytes_written_at_start);
    // TODO what if out_bytes > the original length? sanity check.

    // TODO reimplement with checks. also redundant.
    PERFETTO_DLOG("pop. stack:%zu. idx=%u.  %u < len %u. wr=%llu - %llu", stack_.size(),  state->msg_index,  cur_msg_bytes, state->size_field_len, state->out_bytes_written_at_start, out_.written());  // DNS
    // PERFETTO_CHECK(cur_msg_bytes < (1u << (state->size_field_len * 7)));
    proto_utils::WriteRedundantVarInt(cur_msg_bytes, state->size_field,
                                      state->size_field_len);

    const uint32_t in_bytes = state->in_bytes;
    stack_.pop_back();
    PERFETTO_DCHECK(!stack_.empty());  // TODO sanitize.
    state = &stack_.back();
    PERFETTO_DLOG("%u + %u =  %u",stack_.back().in_bytes, in_bytes, stack_.back().in_bytes + in_bytes);  // DNS
    state->in_bytes += in_bytes;
  }
  if (push_next_state) {
    stack_.emplace_back(std::move(next_state));
    state = &stack_.back();
  }
  // TODO add option to log fields used.
}

}  // namespace protozero
