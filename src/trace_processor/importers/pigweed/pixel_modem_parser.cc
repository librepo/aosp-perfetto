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

#include "src/trace_processor/importers/pigweed/pixel_modem_parser.h"
#include "src/trace_processor/importers/common/async_track_set_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/pigweed/pw_tokenizer/token_database.h"

// #include "perfetto/base/build_config.h"
// #include "perfetto/ext/base/string_writer.h"
// #include "perfetto/protozero/scattered_heap_buffer.h"
// #include "src/trace_processor/importers/common/machine_tracker.h"
// #include "src/trace_processor/importers/common/track_tracker.h"
// #include "src/trace_processor/importers/proto/android_probes_parser.h"
// #include "src/trace_processor/importers/proto/android_probes_tracker.h"
// #include "src/trace_processor/importers/proto/packet_sequence_state_generation.h"
// #include "src/trace_processor/sorter/trace_sorter.h"

// #include "protos/perfetto/common/android_energy_consumer_descriptor.pbzero.h"
// #include "protos/perfetto/trace/android/pixel_modem_events.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {
namespace trace_processor {

//using perfetto::protos::pbzero::TracePacket;
using protozero::ConstBytes;

PixelModemParser::PixelModemParser(TraceProcessorContext* context)
    : context_(context) {}

PixelModemParser::~PixelModemParser() = default;

void PixelModemParser::SetDatabase(ConstBytes blob) {
  PERFETTO_DLOG("database %s (%ld)", blob.data, blob.size);
  std::vector<uint8_t> db(blob.data, blob.data + blob.size);
  pw::tokenizer::TokenDatabase database = pw::tokenizer::TokenDatabase::Create(data);
}

void PixelModemParser::ParseEvent(int64_t ts, ConstBytes blob) {
  PERFETTO_DLOG("event %s (%ld) at %ld", blob.data, blob.size, ts);

  char track_name[] = "Pixel Modem Events";

  StringId track_name_id = context_->storage->InternString(track_name);
  auto set_id =  context_->async_track_set_tracker->InternGlobalTrackSet(track_name_id);
  TrackId id = context_->async_track_set_tracker->Begin(set_id, 0);
  StringId event_name_id = context_->storage->InternString("Pixel event");
  context_->slice_tracker->Begin(ts, id, kNullStringId, event_name_id);
  context_->slice_tracker->End(ts, id);
  context_->async_track_set_tracker->End(set_id, 0);



}

}  // namespace trace_processor
}  // namespace perfetto
