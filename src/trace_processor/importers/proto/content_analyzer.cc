/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include <cstdint>
#include <iostream>
#include <numeric>
#include <utility>

#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/importers/proto/content_analyzer.h"
#include "src/trace_processor/importers/trace.descriptor.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {

ContentAnalyzerModule::ContentAnalyzerModule(TraceProcessorContext* context)
    : context_(context),
      packet_computer_(&pool_,
                       ".perfetto.protos.TracePacket",
                       {".perfetto.protos.TrackEvent"}),
      event_computer_(&pool_, ".perfetto.protos.TrackEvent", {}) {
  base::Status status = pool_.AddFromFileDescriptorSet(kTraceDescriptor.data(),
                                                       kTraceDescriptor.size());
  if (!status.ok()) {
    PERFETTO_ELOG("Could not add TracePacket proto descriptor %s",
                  status.c_message());
  }
  RegisterForAllFields(context_);
}

ModuleResult ContentAnalyzerModule::TokenizePacket(
    const protos::pbzero::TracePacket_Decoder&,
    TraceBlobView* packet,
    int64_t /*packet_timestamp*/,
    PacketSequenceState*,
    uint32_t /*field_id*/) {
  auto& map = aggregated_samples_[{}];
  packet_computer_.Reset(packet->data(), packet->length());
  for (auto sample = packet_computer_.GetNext(); sample.has_value();
       sample = packet_computer_.GetNext()) {
    map[packet_computer_.GetPath()] += *sample;
  }
  return ModuleResult::Ignored();
}

ModuleResult ContentAnalyzerModule::ProcessPacket(
    const TraceBlobView& packet,
    const SampleAnnotation& annotations) {
  auto& map = aggregated_samples_[annotations];
  event_computer_.Reset(packet.data(), packet.length());
  for (auto sample = event_computer_.GetNext(); sample.has_value();
       sample = event_computer_.GetNext()) {
    map[event_computer_.GetPath()] += *sample;
  }

  return ModuleResult::Ignored();
}

void ContentAnalyzerModule::NotifyEndOfFile() {
  // TODO(kraskevich): consider generating a flamegraph-compatable table once
  // Perfetto UI supports custom flamegraphs (b/227644078).
  std::unordered_map<util::SizeProfileComputer::FieldPath,
                     tables::ExperimentalProtoPathTable::Id,
                     util::SizeProfileComputer::FieldPathHasher>
      path_ids;
  uint32_t annotation_set_id = 0;
  for (const auto& annotated_map : aggregated_samples_) {
    for (auto& annotation : annotated_map.first) {
      tables::ExperimentalProtoAnnotationTable::Row annotation_row;
      annotation_row.key = annotation.first;
      annotation_row.value = annotation.second;
      annotation_row.annotation_set_id = annotation_set_id;
      context_->storage->mutable_experimental_proto_annotation_table()->Insert(
          annotation_row);
    }
    for (const auto& sample : annotated_map.second) {
      std::string path_string;
      base::Optional<tables::ExperimentalProtoPathTable::Id> previous_path_id;
      util::SizeProfileComputer::FieldPath path;
      for (auto& field : sample.first) {
        path.push_back(field);
        auto path_id = path_ids.find(path);
        if (path_id != path_ids.end()) {
          *previous_path_id = path_id->second;
          continue;
        }
        tables::ExperimentalProtoPathTable::Row path_row;
        if (field.has_field_name()) {
          path_row.field_name = context_->storage->InternString(
              base::StringView(field.field_name()));
        }
        path_row.field_name = context_->storage->InternString(
            base::StringView(field.type_name()));
        if (previous_path_id)
          path_row.parent_id = *previous_path_id;

        *previous_path_id =
            context_->storage->mutable_experimental_proto_path_table()
                ->Insert(path_row)
                .id;
        path_ids[path] = *previous_path_id;
      }

      tables::ExperimentalProtoContentTable::Row content_row;
      content_row.path = *previous_path_id;
      if (!annotated_map.first.empty())
        content_row.annotation_set_id = annotation_set_id;
      content_row.total_size = static_cast<int64_t>(sample.second);
      context_->storage->mutable_experimental_proto_content_table()->Insert(
          content_row);
    }
    ++annotation_set_id;
  }
  aggregated_samples_.clear();
}

}  // namespace trace_processor
}  // namespace perfetto
