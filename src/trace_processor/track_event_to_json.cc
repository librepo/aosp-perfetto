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

#include "perfetto/ext/trace_processor/track_event_to_json.h"

#include "src/trace_processor/args_tracker.h"
#include "src/trace_processor/clock_tracker.h"
#include "src/trace_processor/event_tracker.h"
#include "src/trace_processor/export_json.h"
#include "src/trace_processor/heap_graph_tracker.h"
#include "src/trace_processor/heap_profile_tracker.h"
#include "src/trace_processor/importers/ftrace/ftrace_module.h"
#include "src/trace_processor/importers/proto/android_probes_module.h"
#include "src/trace_processor/importers/proto/graphics_event_module.h"
#include "src/trace_processor/importers/proto/proto_importer_module.h"
#include "src/trace_processor/importers/proto/proto_trace_parser.h"
#include "src/trace_processor/importers/proto/proto_trace_tokenizer.h"
#include "src/trace_processor/importers/proto/system_probes_module.h"
#include "src/trace_processor/importers/proto/track_event_module.h"
#include "src/trace_processor/process_tracker.h"
#include "src/trace_processor/slice_tracker.h"
#include "src/trace_processor/trace_processor_context.h"
#include "src/trace_processor/trace_sorter.h"
#include "src/trace_processor/trace_storage.h"
#include "src/trace_processor/track_tracker.h"

namespace perfetto {
namespace trace_processor {
namespace json {

TrackEventToJson::TrackEventToJson(const Config& config) {
  context_.reset(new TraceProcessorContext());
  context_->config = config;

  context_->storage.reset(new TraceStorage());
  context_->track_tracker.reset(new TrackTracker(context_.get()));
  context_->args_tracker.reset(new ArgsTracker(context_.get()));
  context_->slice_tracker.reset(new SliceTracker(context_.get()));
  context_->event_tracker.reset(new EventTracker(context_.get()));
  context_->process_tracker.reset(new ProcessTracker(context_.get()));
  context_->clock_tracker.reset(new ClockTracker(context_.get()));
  context_->heap_profile_tracker.reset(new HeapProfileTracker(context_.get()));
  context_->heap_graph_tracker.reset(new HeapGraphTracker(context_.get()));
  context_->ftrace_module.reset(
      new ProtoImporterModule<FtraceModule>(context_.get()));
  context_->track_event_module.reset(
      new ProtoImporterModule<TrackEventModule>(context_.get()));
  context_->systrace_module.reset(
      new ProtoImporterModule<SystraceProtoModule>(context_.get()));
  context_->android_probes_module.reset(
      new ProtoImporterModule<AndroidProbesModule>(context_.get()));
  context_->graphics_event_module.reset(
      new ProtoImporterModule<GraphicsEventModule>(context_.get()));

  // TrackEvents can occur out of order across the whole of the trace.
  int64_t window_size_ns = std::numeric_limits<int64_t>::max();
  tokenizer_ = new ProtoTraceTokenizer(context_.get());
  context_->chunk_reader.reset(tokenizer_);
  context_->sorter.reset(new TraceSorter(context_.get(), window_size_ns));
  context_->parser.reset(new ProtoTraceParser(context_.get()));
}

TrackEventToJson::~TrackEventToJson() = default;

util::Status TrackEventToJson::ParsePackets(std::vector<TracePacket> packets) {
  if (unrecoverable_parse_error_)
    return util::ErrStatus("Previous ParsePacket call failed");

  // TODO(eseckler): Maybe do this in larger chunks (requires more code though).
  for (TracePacket& packet : packets) {
    char* preamble;
    size_t preamble_size;
    std::tie(preamble, preamble_size) = packet.GetProtoPreamble();
    size_t data_size = preamble_size + packet.size();
    std::unique_ptr<uint8_t[]> data(new uint8_t[data_size]);

    size_t wptr = 0;
    memcpy(&data[wptr], preamble, preamble_size);
    wptr += preamble_size;
    for (auto& slice : packet.slices()) {
      memcpy(&data[wptr], slice.start, slice.size);
      wptr += slice.size;
    }

    TraceBlobView blob(std::move(data), /*offset=*/0, data_size);
    auto status = tokenizer_->ParsePacket(std::move(blob));
    unrecoverable_parse_error_ |= !status.ok();
    if (!status.ok())
      return status;
  }
  return util::OkStatus();
}

void TrackEventToJson::NotifyEndOfFile() {
  if (unrecoverable_parse_error_)
    return;

  context_->sorter->ExtractEventsForced();
  context_->event_tracker->FlushPendingEvents();
  context_->slice_tracker->FlushPendingSlices();
}

util::Status TrackEventToJson::ExportJson(
    OutputWriter* output,
    ArgumentFilterPredicate argument_filter,
    MetadataFilterPredicate metadata_filter,
    LabelFilterPredicate label_filter) {
  return json::ExportJson(context_->storage.get(), output, argument_filter,
                          metadata_filter, label_filter);
}

}  // namespace json
}  // namespace trace_processor
}  // namespace perfetto
