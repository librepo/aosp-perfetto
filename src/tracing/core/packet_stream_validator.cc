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
#include "perfetto/ext/base/utils.h"
#include "perfetto/protozero/proto_utils.h"

#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {

namespace {

using protozero::proto_utils::ProtoWireType;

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
// |              |              |            |                          |  |
// |       <Varint>        <Fixed 32/64>     <Length-delimited field>    |  |
// |          V                  |                      V                |  |
// |  +------------------+       |               +--------------+        |  |
// |  | Read field value |       |               | Read length  |        |  |
// |  | (another varint) |       |               |   (varint)   |        |  |
// |  +------------------+       |               +--------------+        |  |
// |           |                 V                      V                |  |
// +-----------+           +------------+      +-----------------+       |  |
//                         | Skip 4/8 B |      | Skip $len bytes |-------+  |
//                         +------------+      +-----------------+          |
//                               |                                          |
//                               +------------------------------------------+

class ParserFSM {
 public:
  void Push(uint8_t nibble) {
    PERFETTO_DCHECK(!skip_bytes_);
    varint_ |= static_cast<uint64_t>(nibble & 0x7F) << varint_shift_;
    varint_shift_ += 7;
    if (nibble & 0x80)
      return;
    uint64_t varint = varint_;
    varint_ = 0;
    varint_shift_ = 0;

    switch (state_) {
      case kFieldPreamble: {
        auto field_type = varint & 7;  // 00000111
        auto field_id = static_cast<int32_t>(varint >> 3);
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
        state_ = kFieldPreamble;
        return;
      }

      case kSubmessageLen: {
        if (varint > protozero::proto_utils::kMaxMessageLength) {
          state_ = kMessageTooBig;
          return;
        }
        skip_bytes_ = static_cast<size_t>(varint);
        state_ = kSkipBytes;
        return;
      }

      case kSkipBytes:
      case kWroteReservedField:
      case kUnknownFieldType:
      case kMessageTooBig:
        // Persistent error states.
        return;

    }  // switch(state_)
  }

  void DecrementSkipBytes(size_t n) {
    PERFETTO_DCHECK(state_ == kSkipBytes);
    PERFETTO_DCHECK(n <= skip_bytes_);
    skip_bytes_ -= n;
    if (skip_bytes_ == 0)
      state_ = kFieldPreamble;
  }

  bool valid() const { return state_ == kFieldPreamble && varint_shift_ == 0; }
  int state() const { return static_cast<int>(state_); }
  size_t skip_bytes() const { return skip_bytes_; }

 private:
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
  uint32_t varint_shift_ = 0;
};

}  // namespace

// static
bool PacketStreamValidator::Validate(const Slices& slices) {
  ParserFSM fsm;
  for (const Slice& slice : slices) {
    for (size_t i = 0; i < slice.size;) {
      size_t skip_bytes = std::min(fsm.skip_bytes(), slice.size - i);
      if (skip_bytes) {
        fsm.DecrementSkipBytes(skip_bytes);
        i += skip_bytes;
      } else {
        fsm.Push(*(reinterpret_cast<const uint8_t*>(slice.start) + i));
        i++;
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
