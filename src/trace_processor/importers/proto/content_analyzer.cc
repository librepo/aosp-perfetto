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
    : context_(context) {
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
  util::SizeProfileComputer computer(&pool_, {".perfetto.protos.TrackEvent"});
  auto& map = aggregated_samples_[{}];
  computer.Init(packet->data(), packet->length(),
                ".perfetto.protos.TracePacket");
  for (auto sample = computer.GetNext(); sample.has_value();
       sample = computer.GetNext()) {
    map[computer.GetPath()] += *sample;
  }
  return ModuleResult::Ignored();
}

ModuleResult ContentAnalyzerModule::ProcessPacket(
    const TraceBlobView& packet,
    const std::string& message_type,
    const SampleAnnotation& annotations) {
  util::SizeProfileComputer computer(&pool_, {});

  auto& map = aggregated_samples_[annotations];
  computer.Init(packet.data(), packet.length(), message_type);
  for (auto sample = computer.GetNext(); sample.has_value();
       sample = computer.GetNext()) {
    map[computer.GetPath()] += *sample;
  }

  return ModuleResult::Ignored();
}

void ContentAnalyzerModule::NotifyEndOfFile() {
  // TODO(kraskevich): consider generating a flamegraph-compatable table once
  // Perfetto UI supports custom flamegraphs (b/227644078).
  for (const auto& annotated_map : aggregated_samples_) {
    std::string annotation_string;
    for (auto& annotation : annotated_map.first) {
      annotation_string.append(
          context_->storage->GetString(annotation.first) + ":" +
          context_->storage->GetString(annotation.second) + ";");
    }
    for (const auto& sample : annotated_map.second) {
      std::string path_string;
      for (auto& field : sample.first) {
        if (field.has_field_name())
          path_string.append(field.field_name());
        path_string.append(field.type_name());
      }
      tables::ExperimentalProtoContentTable::Row row;
      row.path = context_->storage->InternString(base::StringView(path_string));
      row.total_size = static_cast<int64_t>(sample.second);
      context_->storage->mutable_experimental_proto_content_table()->Insert(
          row);
    }
  }
  aggregated_samples_.clear();
}

}  // namespace trace_processor
}  // namespace perfetto
