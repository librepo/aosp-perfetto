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

#ifndef SRC_TRACE_PROCESSOR_MEMORY_TRACKER_H_
#define SRC_TRACE_PROCESSOR_MEMORY_TRACKER_H_

#include <deque>

#include "src/trace_processor/importers/proto/proto_incremental_state.h"
#include "src/trace_processor/trace_storage.h"

#include "protos/perfetto/trace/gpu/vulkan_memory_event.pbzero.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class VulkanMemoryTracker {
 public:
  using SourceStringId = uint64_t;

  enum class InternedStringType {
    kVulkanMemoryKey,
    kFunctionName,
  };

  class InternLookup {
   public:
    virtual ~InternLookup();
    virtual base::Optional<base::StringView> GetString(
        VulkanMemoryTracker::SourceStringId,
        VulkanMemoryTracker::InternedStringType) const = 0;
  };

  explicit VulkanMemoryTracker(TraceProcessorContext* context);
  ~VulkanMemoryTracker() = default;

  base::Optional<StringId> FindString(SourceStringId,
                                      const InternLookup*,
                                      InternedStringType);
  base::Optional<StringId> FindSourceString(SourceStringId);
  base::Optional<StringId> FindTypeString(SourceStringId);

 private:
  TraceProcessorContext* const context_;
  const StringId empty_;

  std::unordered_map<SourceStringId, StringId> source_string_map_;
  std::unordered_map<SourceStringId, StringId> type_string_map_;

  std::unordered_map<uint64_t, int> found;
  std::unordered_map<uint64_t, int> not_found;

  void SetupSourceAndTypeInternedStrings();
};

class VulkanMemoryEventInternLookup : public VulkanMemoryTracker::InternLookup {
 public:
  VulkanMemoryEventInternLookup(PacketSequenceState* seq_state,
                                size_t seq_state_generation)
      : seq_state_(seq_state), seq_state_generation_(seq_state_generation) {}

  base::Optional<base::StringView> GetString(
      VulkanMemoryTracker::SourceStringId,
      VulkanMemoryTracker::InternedStringType) const override;

 private:
  PacketSequenceState* seq_state_;
  size_t seq_state_generation_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_MEMORY_TRACKER_H_
