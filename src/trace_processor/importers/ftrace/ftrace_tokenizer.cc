/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/trace_processor/importers/ftrace/ftrace_tokenizer.h"

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/proto_utils.h"
#include "src/trace_processor/storage/stats.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/trace_sorter.h"
#include "src/trace_processor/util/status_macros.h"

#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"

namespace perfetto {
namespace trace_processor {

using protozero::ProtoDecoder;
using protozero::proto_utils::MakeTagVarInt;
using protozero::proto_utils::ParseVarInt;

using protos::pbzero::BuiltinClock;
using protos::pbzero::FtraceClock;
using protos::pbzero::FtraceEventBundle;

namespace {

static constexpr uint32_t kGlobalSequenceScopedClockId = 64;

PERFETTO_ALWAYS_INLINE base::Optional<int64_t> ResolveTraceTime(
    TraceProcessorContext* context,
    ClockTracker::ClockId clock_id,
    int64_t ts) {
  // On most traces (i.e. P+), the clock should be BOOTTIME.
  if (PERFETTO_LIKELY(clock_id == BuiltinClock::BUILTIN_CLOCK_BOOTTIME))
    return ts;
  return context->clock_tracker->ToTraceTime(clock_id, ts);
}

}  // namespace

PERFETTO_ALWAYS_INLINE
base::Status FtraceTokenizer::TokenizeFtraceBundle(
    TraceBlobView bundle,
    PacketSequenceState* state,
    uint32_t packet_sequence_id) {
  protos::pbzero::FtraceEventBundle::Decoder decoder(bundle.data(),
                                                     bundle.length());

  // Scan the ftrace events for the print packet
  int64_t clock = decoder.ftrace_clock();
  if (clock == FtraceClock::FTRACE_CLOCK_GLOBAL && !seen_ftrace_clock_sync_) {
    if (!ScanFtraceClockSyncPrintEvent(decoder, packet_sequence_id)) {
      ftrace_clock_sync_pending_bundles_.push_back(PendingBundle{
          std::move(bundle), state->current_generation(), packet_sequence_id});
      return base::OkStatus();
    }
    seen_ftrace_clock_sync_ = true;
    RETURN_IF_ERROR(TokenizeClockSyncPendingBundles());
  }
  return TokenizeFtraceBundle(std::move(bundle), decoder,
                              state->current_generation(), packet_sequence_id);
}

base::Status FtraceTokenizer::TokenizeFtraceBundle(
    TraceBlobView bundle,
    const protos::pbzero::FtraceEventBundle::Decoder& decoder,
    std::shared_ptr<PacketSequenceStateGeneration> generation,
    uint32_t packet_sequence_id) {
  if (PERFETTO_UNLIKELY(!decoder.has_cpu())) {
    PERFETTO_ELOG("CPU field not found in FtraceEventBundle");
    context_->storage->IncrementStats(stats::ftrace_bundle_tokenizer_errors);
    return base::OkStatus();
  }

  uint32_t cpu = decoder.cpu();
  ClockTracker::ClockId clock_id;
  switch (decoder.ftrace_clock()) {
    case FtraceClock::FTRACE_CLOCK_UNSPECIFIED:
      clock_id = BuiltinClock::BUILTIN_CLOCK_BOOTTIME;
      break;
    case FtraceClock::FTRACE_CLOCK_GLOBAL:
      clock_id = ClockTracker::SeqScopedClockIdToGlobal(
          packet_sequence_id, kGlobalSequenceScopedClockId);
      break;
    case FtraceClock::FTRACE_CLOCK_LOCAL:
      return util::ErrStatus("Unable to parse ftrace packets with local clock");
    default:
      return util::ErrStatus(
          "Unable to parse ftrace packets with unknown clock");
  }

  if (decoder.has_compact_sched()) {
    TokenizeFtraceCompactSched(cpu, clock_id, decoder.compact_sched());
  }

  for (auto it = decoder.event(); it; ++it) {
    size_t off = bundle.offset_of(it->data());
    TokenizeFtraceEvent(cpu, clock_id, bundle.slice(off, it->size()),
                        generation);
  }
  return util::OkStatus();
}

PERFETTO_ALWAYS_INLINE
void FtraceTokenizer::TokenizeFtraceEvent(
    uint32_t cpu,
    ClockTracker::ClockId clock_id,
    TraceBlobView event,
    std::shared_ptr<PacketSequenceStateGeneration> generation) {
  constexpr auto kTimestampFieldNumber =
      protos::pbzero::FtraceEvent::kTimestampFieldNumber;
  constexpr auto kTimestampFieldTag = MakeTagVarInt(kTimestampFieldNumber);

  const uint8_t* data = event.data();
  const size_t length = event.length();
  ProtoDecoder decoder(data, length);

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
    if (auto ts_field = decoder.FindField(kTimestampFieldNumber)) {
      timestamp_found = true;
      raw_timestamp = ts_field.as_uint64();
    }
  }

  if (PERFETTO_UNLIKELY(!timestamp_found)) {
    PERFETTO_ELOG("Timestamp field not found in FtraceEvent");
    context_->storage->IncrementStats(stats::ftrace_bundle_tokenizer_errors);
    return;
  }

  // ClockTracker will increment some error stats if it failed to convert the
  // timestamp so just return.
  int64_t int64_timestamp = static_cast<int64_t>(raw_timestamp);
  base::Optional<int64_t> timestamp =
      ResolveTraceTime(context_, clock_id, int64_timestamp);
  if (!timestamp)
    return;
  context_->sorter->PushFtraceEvent(cpu, *timestamp, std::move(event),
                                    std::move(generation));
}

PERFETTO_ALWAYS_INLINE
void FtraceTokenizer::TokenizeFtraceCompactSched(uint32_t cpu,
                                                 ClockTracker::ClockId clock_id,
                                                 protozero::ConstBytes packet) {
  FtraceEventBundle::CompactSched::Decoder compact_sched(packet);

  // Build the interning table for comm fields.
  std::vector<StringId> string_table;
  string_table.reserve(512);
  for (auto it = compact_sched.intern_table(); it; it++) {
    StringId value = context_->storage->InternString(*it);
    string_table.push_back(value);
  }

  TokenizeFtraceCompactSchedSwitch(cpu, clock_id, compact_sched, string_table);
  TokenizeFtraceCompactSchedWaking(cpu, clock_id, compact_sched, string_table);
}

void FtraceTokenizer::TokenizeFtraceCompactSchedSwitch(
    uint32_t cpu,
    ClockTracker::ClockId clock_id,
    const FtraceEventBundle::CompactSched::Decoder& compact,
    const std::vector<StringId>& string_table) {
  // Accumulator for timestamp deltas.
  int64_t timestamp_acc = 0;

  // The events' fields are stored in a structure-of-arrays style, using packed
  // repeated fields. Walk each repeated field in step to recover individual
  // events.
  bool parse_error = false;
  auto timestamp_it = compact.switch_timestamp(&parse_error);
  auto pstate_it = compact.switch_prev_state(&parse_error);
  auto npid_it = compact.switch_next_pid(&parse_error);
  auto nprio_it = compact.switch_next_prio(&parse_error);
  auto comm_it = compact.switch_next_comm_index(&parse_error);
  for (; timestamp_it && pstate_it && npid_it && nprio_it && comm_it;
       ++timestamp_it, ++pstate_it, ++npid_it, ++nprio_it, ++comm_it) {
    InlineSchedSwitch event{};

    // delta-encoded timestamp
    timestamp_acc += static_cast<int64_t>(*timestamp_it);
    int64_t event_timestamp = timestamp_acc;

    // index into the interned string table
    PERFETTO_DCHECK(*comm_it < string_table.size());
    event.next_comm = string_table[*comm_it];

    event.prev_state = *pstate_it;
    event.next_pid = *npid_it;
    event.next_prio = *nprio_it;

    base::Optional<int64_t> timestamp =
        ResolveTraceTime(context_, clock_id, event_timestamp);
    if (!timestamp)
      return;
    context_->sorter->PushInlineFtraceEvent(cpu, *timestamp, event);
  }

  // Check that all packed buffers were decoded correctly, and fully.
  bool sizes_match =
      !timestamp_it && !pstate_it && !npid_it && !nprio_it && !comm_it;
  if (parse_error || !sizes_match)
    context_->storage->IncrementStats(stats::compact_sched_has_parse_errors);
}

void FtraceTokenizer::TokenizeFtraceCompactSchedWaking(
    uint32_t cpu,
    ClockTracker::ClockId clock_id,
    const FtraceEventBundle::CompactSched::Decoder& compact,
    const std::vector<StringId>& string_table) {
  // Accumulator for timestamp deltas.
  int64_t timestamp_acc = 0;

  // The events' fields are stored in a structure-of-arrays style, using packed
  // repeated fields. Walk each repeated field in step to recover individual
  // events.
  bool parse_error = false;
  auto timestamp_it = compact.waking_timestamp(&parse_error);
  auto pid_it = compact.waking_pid(&parse_error);
  auto tcpu_it = compact.waking_target_cpu(&parse_error);
  auto prio_it = compact.waking_prio(&parse_error);
  auto comm_it = compact.waking_comm_index(&parse_error);

  for (; timestamp_it && pid_it && tcpu_it && prio_it && comm_it;
       ++timestamp_it, ++pid_it, ++tcpu_it, ++prio_it, ++comm_it) {
    InlineSchedWaking event{};

    // delta-encoded timestamp
    timestamp_acc += static_cast<int64_t>(*timestamp_it);
    int64_t event_timestamp = timestamp_acc;

    // index into the interned string table
    PERFETTO_DCHECK(*comm_it < string_table.size());
    event.comm = string_table[*comm_it];

    event.pid = *pid_it;
    event.target_cpu = *tcpu_it;
    event.prio = *prio_it;

    base::Optional<int64_t> timestamp =
        ResolveTraceTime(context_, clock_id, event_timestamp);
    if (!timestamp)
      return;
    context_->sorter->PushInlineFtraceEvent(cpu, *timestamp, event);
  }

  // Check that all packed buffers were decoded correctly, and fully.
  bool sizes_match =
      !timestamp_it && !pid_it && !tcpu_it && !prio_it && !comm_it;
  if (parse_error || !sizes_match)
    context_->storage->IncrementStats(stats::compact_sched_has_parse_errors);
}

base::Status FtraceTokenizer::TokenizeClockSyncPendingBundles() {
  for (auto& bundle : ftrace_clock_sync_pending_bundles_) {
    protos::pbzero::FtraceEventBundle::Decoder decoder(bundle.view.data(),
                                                       bundle.view.length());
    RETURN_IF_ERROR(TokenizeFtraceBundle(std::move(bundle.view), decoder,
                                         bundle.generation,
                                         bundle.packet_sequence_id));
  }
  ftrace_clock_sync_pending_bundles_.clear();
  return base::OkStatus();
}

bool FtraceTokenizer::ScanFtraceClockSyncPrintEvent(
    const protos::pbzero::FtraceEventBundle::Decoder& decoder,
    uint32_t packet_sequence_id) {
  constexpr auto kPrintFieldNumber =
      protos::pbzero::FtraceEvent::kPrintFieldNumber;
  constexpr auto kTimestampFieldNumber =
      protos::pbzero::FtraceEvent::kTimestampFieldNumber;
  static constexpr char kMonoTsField[] = "mono_ts=";

  for (auto it = decoder.event(); it; ++it) {
    ProtoDecoder event(*it);
    auto print_field = event.FindField(kPrintFieldNumber);
    if (!print_field)
      continue;

    protos::pbzero::PrintFtraceEvent::Decoder print(print_field.as_bytes());
    base::StringView buf(print.buf());
    if (!buf.StartsWith("perfetto_clock_sync"))
      continue;

    size_t mono_ts_idx = buf.find(kMonoTsField);
    if (mono_ts_idx == base::StringView::npos)
      continue;

    size_t newline_idx = buf.find("\n");
    if (newline_idx == base::StringView::npos)
      continue;

    size_t start_idx = mono_ts_idx + strlen(kMonoTsField);
    std::string mono_ts_str =
        buf.substr(start_idx, newline_idx - start_idx).ToStdString();
    base::Optional<int64_t> opt_mono_ts =
        base::CStringToInt64(mono_ts_str.c_str());
    if (!opt_mono_ts)
      continue;

    auto ts_field = event.FindField(kTimestampFieldNumber);
    if (!ts_field)
      continue;
    int64_t global_ts = ts_field.as_int64();

    ClockTracker::ClockId global_id = ClockTracker::SeqScopedClockIdToGlobal(
        packet_sequence_id, kGlobalSequenceScopedClockId);
    context_->clock_tracker->AddSnapshot(
        {ClockTracker::ClockValue(global_id, global_ts),
         ClockTracker::ClockValue(BuiltinClock::BUILTIN_CLOCK_MONOTONIC,
                                  *opt_mono_ts)});
    return true;
  }
  return false;
}

}  // namespace trace_processor
}  // namespace perfetto
