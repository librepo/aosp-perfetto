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

#include <optional>

#include "src/trace_processor/importers/etw/etw_tokenizer.h"

#include "perfetto/base/logging.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/proto_utils.h"
#include "src/trace_processor/importers/proto/packet_sequence_state.h"
#include "src/trace_processor/sorter/trace_sorter.h"
#include "src/trace_processor/storage/stats.h"
#include "src/trace_processor/storage/trace_storage.h"

#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "protos/perfetto/trace/etw/etw_event.pbzero.h"
#include "protos/perfetto/trace/etw/etw_event_bundle.pbzero.h"

namespace perfetto {
namespace trace_processor {

using protozero::ProtoDecoder;
using protozero::proto_utils::MakeTagVarInt;
using protozero::proto_utils::ParseVarInt;

using protos::pbzero::BuiltinClock;
using protos::pbzero::EtwTraceEventBundle;

PERFETTO_ALWAYS_INLINE
base::Status EtwTokenizer::TokenizeEtwBundle(TraceBlobView bundle,
                                             PacketSequenceState* state) {
  protos::pbzero::EtwTraceEventBundle::Decoder decoder(bundle.data(),
                                                       bundle.length());
  // Cpu id can either be in the etw bundle or inside the individual etw proto.
  // If we have at this level we just use this ID else we will use the fallback
  // ID inside the etw.proto.
  uint32_t bundle_cpu =
      decoder.has_cpu() ? decoder.cpu() : static_cast<uint32_t>(-1);
  for (auto it = decoder.event(); it; ++it) {
    TokenizeEtwEvent(bundle_cpu, bundle.slice(it->data(), it->size()), state);
  }
  return base::OkStatus();
}

PERFETTO_ALWAYS_INLINE
void EtwTokenizer::TokenizeEtwEvent(uint32_t maybe_cpu,
                                    TraceBlobView event,
                                    PacketSequenceState* state) {
  constexpr auto kTimestampFieldNumber =
      protos::pbzero::EtwTraceEvent::kTimestampFieldNumber;
  constexpr auto kTimestampFieldTag = MakeTagVarInt(kTimestampFieldNumber);
  const uint8_t* data = event.data();
  const size_t length = event.length();
  ProtoDecoder decoder(data, length);
  uint32_t cpu;

  protos::pbzero::EtwTraceEvent::Decoder etw_decoder(data, length);
  // Check if we have cpu in the etw event. In case, event does not contain cpu
  // info pass etw event bundle cpu. Not not every etw bundle will have cpu
  // information.
  if (etw_decoder.has_cpu()) {
    cpu = etw_decoder.cpu();
  } else {
    if (PERFETTO_UNLIKELY(maybe_cpu < static_cast<uint32_t>(0))) {
      PERFETTO_ELOG("CPU field not found in EtwEvent and/or EtwEventBundle");
    }
    cpu = maybe_cpu;
  }

  static constexpr uint32_t kMaxCpuCount = 1024;
  if (PERFETTO_UNLIKELY(cpu >= kMaxCpuCount)) {
    PERFETTO_ELOG(
        "CPU %u is greater than maximum allowed of %u. This is likely because "
        "of trace corruption",
        cpu, kMaxCpuCount);
  }

  // Speculate on the fact that the timestamp is often the 1st field of the
  // event.
  uint64_t raw_timestamp = 0;
  bool timestamp_found = false;
  if (PERFETTO_LIKELY(length > 10 && data[0] == kTimestampFieldTag)) {
    // Fastpath.
    const uint8_t* next = ParseVarInt(data + 1, data + 11, &raw_timestamp);
    timestamp_found = next != data + 1;
    decoder.Reset(next);
  } else {
    // Slowpath.
    if (auto ts_field = etw_decoder.FindField(kTimestampFieldNumber)) {
      timestamp_found = true;
      raw_timestamp = ts_field.as_uint64();
    }
  }

  if (PERFETTO_UNLIKELY(!timestamp_found)) {
    PERFETTO_ELOG("Timestamp field not found in EtwEvent");
    // context_->storage->IncrementStats(stats::ftrace_bundle_tokenizer_errors);
    return;
  }

  // ClockTracker will increment some error stats if it failed to convert the
  // timestamp so just return.
  base::StatusOr<int64_t> timestamp = static_cast<int64_t>(raw_timestamp);

  context_->sorter->PushEtwEvent(cpu, *timestamp, std::move(event),
                                 state->current_generation());
}

}  // namespace trace_processor
}  // namespace perfetto
