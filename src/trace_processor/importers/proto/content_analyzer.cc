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

#include <numeric>
#include <utility>

#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/importers/proto/content_analyzer.h"
#include "src/trace_processor/importers/trace.descriptor.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {

namespace {
using ::google::protobuf::FileDescriptorSet;
}  // namespace

ContentAnalyzer::ContentAnalyzer(TraceProcessorContext* context)
    : context_(context),
      pool_(::google::protobuf::DescriptorPool::generated_pool()) {
  FileDescriptorSet desc_set;
  PERFETTO_DCHECK(desc_set.ParseFromArray(kTraceDescriptor.data(),
                                          kTraceDescriptor.size()));
  for (const auto& file_desc : desc_set.file()) {
    pool_.BuildFile(file_desc);
  }
  packet_descriptor_ =
      pool_.FindMessageTypeByName("perfetto.protos.TracePacket");
  PERFETTO_DCHECK(packet_descriptor_);
}

void ContentAnalyzer::ProcessPacket(const TraceBlobView& packet) {
  util::SizeProfileComputer computer;
  auto packet_map =
      computer.Compute(packet.data(), packet.length(), packet_descriptor_);
  for (auto it = packet_map.GetIterator(); it; ++it) {
    auto& aggregated_samples_for_path = aggregated_samples_[it.key()];
    aggregated_samples_for_path.insert(aggregated_samples_for_path.end(),
                                       it.value().begin(), it.value().end());
  }
}

void ContentAnalyzer::NotifyEndOfFile() {
  std::vector<std::pair<long, std::string>> samples;
  for (auto it = aggregated_samples_.GetIterator(); it; ++it) {
    auto k = base::Join(it.key(), "#");
    auto s = std::accumulate(it.value().begin(), it.value().end(), 0L);
    samples.emplace_back(s, k);
  }
  std::sort(samples.begin(), samples.end());
  std::reverse(samples.begin(), samples.end());
  for (const auto& s : samples) {
    PERFETTO_ELOG("Proto field_path=%s total_size=%li", s.second.c_str(),
                  s.first);
    tables::ExperimentalProtoContentTable::Row row;
    row.path = context_->storage->InternString(base::StringView(s.second));
    row.total_size = s.first;
    context_->storage->mutable_experimental_proto_content_table()->Insert(row);
  }
}

}  // namespace trace_processor
}  // namespace perfetto
