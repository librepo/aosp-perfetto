/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/trace_processor/sorter/tokenized_object_store.h"

#include "perfetto/ext/base/optional.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/sorter/sorter_common.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

TEST(TokenizedObjectStoreUnittest, TracePacketDataInOut) {
  TokenizedObjectStore store;
  TimestampedEvent evt;

  TraceProcessorContext context;
  PacketSequenceState state(&context);
  TraceBlobView tbv(TraceBlob::Allocate(1024));
  TracePacketData tpd{tbv.copy(), state.current_generation()};
  store.Append(evt, TimestampedEvent::Type::kTracePacket, std::move(tpd));

  ASSERT_EQ(evt.event_type, TimestampedEvent::Type::kTracePacket);
  ASSERT_EQ(evt.variant, 1024u);

  TracePacketData extracted = store.Extract<TracePacketData>(evt);
  ASSERT_EQ(extracted.packet, tbv);
  ASSERT_EQ(extracted.sequence_state, state.current_generation());
}

TEST(TokenizedObjectStoreUnittest, TrackEventDataInOut) {
  TokenizedObjectStore store;
  TimestampedEvent evt;

  TraceProcessorContext context;
  PacketSequenceState state(&context);
  TraceBlobView tbv(TraceBlob::Allocate(1234));
  TrackEventData ted(tbv.copy(), state.current_generation());
  ted.thread_instruction_count = 123;
  ted.extra_counter_values = {10, 2, 0, 0, 0, 0, 0, 0};
  auto counter_array = ted.extra_counter_values;
  store.Append(evt, TimestampedEvent::Type::kTrackEvent, std::move(ted));

  ASSERT_EQ(evt.event_type, TimestampedEvent::Type::kTrackEvent);
  ASSERT_EQ(evt.variant, 1234u);

  TrackEventData extracted = store.Extract<TrackEventData>(evt);
  ASSERT_EQ(extracted.trace_packet_data.packet, tbv);
  ASSERT_EQ(extracted.trace_packet_data.sequence_state,
            state.current_generation());
  ASSERT_EQ(extracted.thread_instruction_count, 123);
  ASSERT_EQ(extracted.thread_timestamp, base::nullopt);
  ASSERT_EQ(extracted.counter_value, 0.0);
  ASSERT_EQ(extracted.extra_counter_values, counter_array);
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
