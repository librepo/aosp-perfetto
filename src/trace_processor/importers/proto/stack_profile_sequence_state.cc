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

#include "src/trace_processor/importers/proto/stack_profile_sequence_state.h"

#include <optional>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_view.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_common.pbzero.h"
#include "src/trace_processor/importers/common/address_range.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/stack_profile_tracker.h"
#include "src/trace_processor/importers/proto/packet_sequence_state.h"
#include "src/trace_processor/importers/proto/profile_packet_utils.h"
#include "src/trace_processor/storage/stats.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {
namespace {
base::StringView ToStringView(protozero::ConstBytes bytes) {
  return base::StringView(reinterpret_cast<const char*>(bytes.data),
                          bytes.size);
}
}  // namespace

std::optional<MappingId> StackProfileSequenceState::FindOrInsertMapping(
    uint64_t iid) {
  if (MappingId* id = cached_mappings_.Find(iid); id) {
    return *id;
  }
  auto* decoder = sequence_state_.current_generation()
                      ->LookupInternedMessage<
                          protos::pbzero::InternedData::kMappingsFieldNumber,
                          protos::pbzero::Mapping>(iid);
  if (!decoder) {
    sequence_state_.context()->storage->IncrementStats(
        stats::stackprofile_invalid_mapping_id);
    return std::nullopt;
  }
  std::optional<base::StringView> build_id =
      LookupInternedBuildId(decoder->build_id());
  if (!build_id) {
    return std::nullopt;
  }

  std::vector<base::StringView> path_components;
  for (auto it = decoder->path_string_ids(); it; ++it) {
    std::optional<base::StringView> str = LookupInternedSourcePath(*it);
    if (!str) {
      return std::nullopt;
    }
    path_components.push_back(*str);
  }
  std::string path = ProfilePacketUtils::MakeMappingName(path_components);

  StackProfileTracker::CreateMappingParams params;
  params.build_id = *build_id;
  params.exact_offset = decoder->exact_offset();
  params.start_offset = decoder->start_offset();
  params.range = AddressRange(decoder->start(), decoder->end());
  params.load_bias = decoder->load_bias();
  params.name = base::StringView(path);
  MappingId mapping_id =
      sequence_state_.context()->stack_profile_tracker->InternMapping(params);
  cached_mappings_.Insert(iid, mapping_id);
  return mapping_id;
}

std::optional<base::StringView>
StackProfileSequenceState::LookupInternedBuildId(uint64_t iid) {
  auto* decoder = sequence_state_.current_generation()
                      ->LookupInternedMessage<
                          protos::pbzero::InternedData::kBuildIdsFieldNumber,
                          protos::pbzero::InternedString>(iid);
  if (!decoder) {
    sequence_state_.context()->storage->IncrementStats(
        stats::stackprofile_invalid_string_id);
    return std::nullopt;
  }

  return ToStringView(decoder->str());
}

std::optional<base::StringView>
StackProfileSequenceState::LookupInternedSourcePath(uint64_t iid) {
  auto* decoder =
      sequence_state_.current_generation()
          ->LookupInternedMessage<
              protos::pbzero::InternedData::kMappingPathsFieldNumber,
              protos::pbzero::InternedString>(iid);
  if (!decoder) {
    sequence_state_.context()->storage->IncrementStats(
        stats::stackprofile_invalid_string_id);
    return std::nullopt;
  }

  return ToStringView(decoder->str());
}

std::optional<CallsiteId> StackProfileSequenceState::FindOrInsertCallstack(
    UniquePid upid,
    uint64_t iid) {
  if (CallsiteId* id = cached_callstacks_.Find(iid); id) {
    return *id;
  }
  auto* decoder = sequence_state_.current_generation()
                      ->LookupInternedMessage<
                          protos::pbzero::InternedData::kCallstacksFieldNumber,
                          protos::pbzero::Callstack>(iid);
  if (!decoder) {
    sequence_state_.context()->storage->IncrementStats(
        stats::stackprofile_invalid_callstack_id);
    return std::nullopt;
  }

  std::optional<CallsiteId> parent_callsite_id;
  uint32_t depth = 0;
  for (auto it = decoder->frame_ids(); it; ++it) {
    std::optional<FrameId> frame_id = FindOrInsertFrame(upid, *it);
    if (!frame_id) {
      return std::nullopt;
    }
    parent_callsite_id =
        sequence_state_.context()->stack_profile_tracker->InternCallsite(
            parent_callsite_id, *frame_id, depth);
    ++depth;
  }

  if (!parent_callsite_id) {
    sequence_state_.context()->storage->IncrementStats(
        stats::stackprofile_empty_callstack);
    return std::nullopt;
  }

  cached_callstacks_.Insert(iid, *parent_callsite_id);

  return *parent_callsite_id;
}

std::optional<FrameId> StackProfileSequenceState::FindOrInsertFrame(
    UniquePid upid,
    uint64_t iid) {
  if (FrameId* id = cached_frames_.Find(iid); id) {
    return *id;
  }
  auto* decoder = sequence_state_.current_generation()
                      ->LookupInternedMessage<
                          protos::pbzero::InternedData::kFramesFieldNumber,
                          protos::pbzero::Frame>(iid);
  if (!decoder) {
    sequence_state_.context()->storage->IncrementStats(
        stats::stackprofile_invalid_frame_id);
    return std::nullopt;
  }

  std::optional<MappingId> mapping_id =
      FindOrInsertMapping(decoder->mapping_id());
  if (!mapping_id) {
    return std::nullopt;
  }

  base::StringView function_name;
  if (decoder->function_name_id() != 0) {
    std::optional<base::StringView> func =
        LookupInternedFunctionName(decoder->function_name_id());
    if (!func) {
      return std::nullopt;
    }
    function_name = *func;
  }

  StackProfileTracker::InternFrameResult res =
      sequence_state_.context()->stack_profile_tracker->InternFrame(
          upid, *mapping_id, decoder->rel_pc(), function_name);

  if (!res.is_jitted) {
    cached_frames_.Insert(iid, res.frame_id);
  }

  return res.frame_id;
}

std::optional<base::StringView>
StackProfileSequenceState::LookupInternedFunctionName(uint64_t iid) {
  auto* decoder =
      sequence_state_.current_generation()
          ->LookupInternedMessage<
              protos::pbzero::InternedData::kFunctionNamesFieldNumber,
              protos::pbzero::InternedString>(iid);
  if (!decoder) {
    sequence_state_.context()->storage->IncrementStats(
        stats::stackprofile_invalid_string_id);
    return std::nullopt;
  }

  return ToStringView(decoder->str());
}

// class ProfilePacketInternLookup
//     : public SequenceStackProfileTracker::InternLookup {
//  public:
//   explicit ProfilePacketInternLookup(PacketSequenceStateGeneration*
//   seq_state)
//       : seq_state_(seq_state) {}
//   ~ProfilePacketInternLookup() override;

//   std::optional<base::StringView> GetString(
//       SequenceStackProfileTracker::SourceStringId iid,
//       SequenceStackProfileTracker::InternedStringType type) const override {
//     protos::pbzero::InternedString::Decoder* decoder = nullptr;
//     switch (type) {
//       case SequenceStackProfileTracker::InternedStringType::kBuildId:
//         decoder = seq_state_->LookupInternedMessage<
//             protos::pbzero::InternedData::kBuildIdsFieldNumber,
//             protos::pbzero::InternedString>(iid);
//         break;
//       case SequenceStackProfileTracker::InternedStringType::kFunctionName:
//         decoder = seq_state_->LookupInternedMessage<
//             protos::pbzero::InternedData::kFunctionNamesFieldNumber,
//             protos::pbzero::InternedString>(iid);
//         break;
//       case SequenceStackProfileTracker::InternedStringType::kMappingPath:
//         decoder = seq_state_->LookupInternedMessage<
//             protos::pbzero::InternedData::kMappingPathsFieldNumber,
//             protos::pbzero::InternedString>(iid);
//         break;
//     }
//     if (!decoder)
//       return std::nullopt;
//     return base::StringView(reinterpret_cast<const
//     char*>(decoder->str().data),
//                             decoder->str().size);
//   }

//   std::optional<SequenceStackProfileTracker::SourceMapping> GetMapping(
//       SequenceStackProfileTracker::SourceMappingId iid) const override {
//     auto* decoder = seq_state_->LookupInternedMessage<
//         protos::pbzero::InternedData::kMappingsFieldNumber,
//         protos::pbzero::Mapping>(iid);
//     if (!decoder)
//       return std::nullopt;
//     return ProfilePacketUtils::MakeSourceMapping(*decoder);
//   }

//   std::optional<SequenceStackProfileTracker::SourceFrame> GetFrame(
//       SequenceStackProfileTracker::SourceFrameId iid) const override {
//     auto* decoder = seq_state_->LookupInternedMessage<
//         protos::pbzero::InternedData::kFramesFieldNumber,
//         protos::pbzero::Frame>(iid);
//     if (!decoder)
//       return std::nullopt;
//     return ProfilePacketUtils::MakeSourceFrame(*decoder);
//   }

//   std::optional<SequenceStackProfileTracker::SourceCallstack> GetCallstack(
//       SequenceStackProfileTracker::SourceCallstackId iid) const override {
//     auto* interned_message_view = seq_state_->GetInternedMessageView(
//         protos::pbzero::InternedData::kCallstacksFieldNumber, iid);
//     if (!interned_message_view)
//       return std::nullopt;
//     protos::pbzero::Callstack::Decoder decoder(
//         interned_message_view->message().data(),
//         interned_message_view->message().length());
//     return ProfilePacketUtils::MakeSourceCallstack(std::move(decoder));
//   }

//  private:
//   PacketSequenceStateGeneration* seq_state_;
// };

}  // namespace trace_processor
}  // namespace perfetto
