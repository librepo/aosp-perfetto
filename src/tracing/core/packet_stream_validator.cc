/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include "src/tracing/core/packet_stream_validator.h"

#include <inttypes.h>
#include <stddef.h>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/protozero/proto_utils.h"

#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {

namespace {

const int32_t kReservedFields[] = {
    protos::pbzero::TracePacket::kTrustedUidFieldNumber,
    protos::pbzero::TracePacket::kTrustedPacketSequenceIdFieldNumber,
    protos::pbzero::TracePacket::kTraceConfigFieldNumber,
    protos::pbzero::TracePacket::kTraceStatsFieldNumber,
    protos::pbzero::TracePacket::kCompressedPacketsFieldNumber,
    protos::pbzero::TracePacket::kSynchronizationMarkerFieldNumber,
};

//              +-------------------------------+ <-------------------------+
// +----------> | Read field preamble (varint)  | <----------------------+  |
// |            +-------------------------------+                        |  |
// |                          |                                          |  |
// |                   < varint field? >                                 |  |
// |                   Y /             \  N                              |  |
// |  +------------------+              < fixed 32/64 field? >           |  |
// |  | Read field value |                     N /       \ Y             |  |
// |  | (another varint) |         +--------------+     +------------+   |  |
// |  +------------------+         | Read length  |     | Skip next  |   |  |
// |           |                   |   (varint)   |     | 4/8 bytes  |---+  |
// +-----------+                   +--------------+     +------------+      |
//                                        |                                 |
//                               +-----------------+                        |
//                               | Skip $len bytes |------------------------+
//                               +-----------------+
class ParserFSM {
 public:
  void Push(uint8_t nibble) {
    using protozero::proto_utils::ProtoWireType;
    switch (state_) {
      case kFieldPreamble: {
        base::Optional<uint64_t> value = PushVarint(nibble);
        if (!value.has_value())
          return;
        static constexpr uint8_t kFieldTypeNumBits = 3;
        static constexpr uint64_t kFieldTypeMask = 0x7;  // 0...0111
        auto field_type = *value & kFieldTypeMask;
        auto field_id = static_cast<int32_t>(*value >> kFieldTypeNumBits);
        if (field_id == kReservedFields[0]) {
          state_ = kWroteReservedField;
          return;
        }
        for (size_t i = 0; i < base::ArraySize(kReservedFields); ++i) {
          if (field_id == kReservedFields[i]) {
            state_ = kWroteReservedField;
            return;
          }
        }
        if (field_type == static_cast<uint64_t>(ProtoWireType::kVarInt)) {
          state_ = kVarIntValue;
        } else if (field_type ==
                   static_cast<uint64_t>(ProtoWireType::kFixed32)) {
          skip_bytes_ = 4;
          state_ = kSkipBytes;
        } else if (field_type ==
                   static_cast<uint64_t>(ProtoWireType::kFixed64)) {
          skip_bytes_ = 8;
          state_ = kSkipBytes;
        } else if (field_type ==
                   static_cast<uint64_t>(ProtoWireType::kLengthDelimited)) {
          state_ = kSubmessageLen;
        } else {
          state_ = kUnknownFieldType;
        }
        return;
      }

      case kVarIntValue: {
        base::Optional<uint64_t> value = PushVarint(nibble);
        if (value.has_value())
          state_ = kFieldPreamble;
        return;
      }

      case kSubmessageLen: {
        base::Optional<uint64_t> length = PushVarint(nibble);
        if (!length.has_value())
          return;
        if (*length > protozero::proto_utils::kMaxMessageLength) {
          state_ = kMessageTooBig;
          return;
        }
        skip_bytes_ = static_cast<size_t>(*length);
        state_ = kSkipBytes;
        return;
      }

      case kSkipBytes: {
        PERFETTO_DCHECK(skip_bytes_ > 0);
        if (--skip_bytes_ == 0)
          state_ = kFieldPreamble;
        return;
      }

      case kWroteReservedField:
      case kUnknownFieldType:
      case kMessageTooBig:
        // Persistent error states.
        return;

    }  // switch(state_)
  }

  void MarkBytesSkipped(size_t n) {
    PERFETTO_DCHECK(state_ == kSkipBytes);
    PERFETTO_DCHECK(n <= skip_bytes_);
    skip_bytes_ -= n;
    if (skip_bytes_ == 0)
      state_ = kFieldPreamble;
  }

  bool valid() const { return state_ == kFieldPreamble && varint_index_ == 0; }
  int state() const { return static_cast<int>(state_); }
  size_t skip_bytes() const { return skip_bytes_; }

 private:
  // Returns nullopt if the varint is not yet complete, otherwise returns the
  // decoded varint value and resets the internal state of the varint decoder.
  base::Optional<uint64_t> PushVarint(uint8_t nibble) {
    varint_ |= static_cast<uint64_t>(nibble & 0x7F) << varint_index_;
    varint_index_ += 7;
    if (nibble & 0x80)
      return base::nullopt;
    uint64_t value = varint_;
    varint_ = 0;
    varint_index_ = 0;
    return base::Optional<uint64_t>(value);
  }

  enum State {
    kFieldPreamble = 0,  // Parsing the varint for the field preamble.
    kVarIntValue,        // Parsing the varint value for the field payload.
    kSubmessageLen,      // Parsing the length of the length-delimited field.
    kSkipBytes,          // Skippin bytes for the field payload.

    // Error states:
    kWroteReservedField,  // Tried to set a reserved field id.
    kUnknownFieldType,    // Encountered an invalid field type.
    kMessageTooBig        // Size of the length delimtied message was too big.
  };

  size_t skip_bytes_ = 0;
  State state_ = kFieldPreamble;
  uint64_t varint_ = 0;
  uint32_t varint_index_ = 0;
};

}  // namespace

// static
bool PacketStreamValidator::Validate(const Slices& slices) {
  ParserFSM fsm;
  for (const Slice& slice : slices) {
    for (size_t i = 0; i < slice.size; ++i) {
      fsm.Push(*(reinterpret_cast<const uint8_t*>(slice.start) + i));
      size_t skip = fsm.skip_bytes();
      size_t will_skip = std::min(skip, slice.size - i - 1);
      if (will_skip) {
        fsm.MarkBytesSkipped(will_skip);
        i += will_skip;
      }
    }
  }
  if (!fsm.valid()) {
    PERFETTO_DLOG("Packet validation error (state %d)", fsm.state());
    return false;
  }
  return true;
}

}  // namespace perfetto
