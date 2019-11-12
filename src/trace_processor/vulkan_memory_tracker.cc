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

#include "src/trace_processor/vulkan_memory_tracker.h"

#include <string>
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "src/trace_processor/process_tracker.h"
#include "src/trace_processor/trace_processor_context.h"

#include "perfetto/base/logging.h"

namespace perfetto {
namespace trace_processor {

VulkanMemoryTracker::VulkanMemoryTracker(TraceProcessorContext* context)
    : context_(context),
      vulkan_driver_memory_counter_str("vulkan.mem.driver.scope."),
      vulkan_device_memory_counter_str("vulkan.mem.device.memory.type.") {
  SetupSourceAndTypeInternedStrings();
}

void VulkanMemoryTracker::SetupSourceAndTypeInternedStrings() {
  std::unordered_map<int, std::string> event_sources({
      {0, "UNKNOWN_SOURCE"},
      {1, "DEVICE"},
      {2, "HOST"},
      {3, "GPU_DEVICE_MEMORY"},
      {4, "GPU_BUFFER"},
      {5, "GPU_IMAGE"},
  });
  for (const auto& source : event_sources) {
    source_string_map_.emplace(
        source.first, context_->storage->InternString(base::StringView(
                          source.second.c_str(), source.second.length())));
  }

  std::unordered_map<int, std::string> event_ops({
      {0, "UNKNOWN_TYPE"},
      {1, "CREATE"},
      {2, "DESTROY"},
      {3, "BIND"},
      {4, "DESTROY_BOUND"},
      {5, "ANNOTATIONS"},
  });
  for (const auto& type : event_ops) {
    operation_string_map_.emplace(
        type.first, context_->storage->InternString(base::StringView(
                        type.second.c_str(), type.second.length())));
  }

  std::unordered_map<int, std::string> scope_strings({
      {0, "UNKNOWN_SCOPE"},
      {1, "COMMAND"},
      {2, "OBJECT"},
      {3, "CACHE"},
      {4, "DEVICE"},
      {5, "INSTANCE"},
  });
  for (const auto& scope : scope_strings) {
    scope_string_map_.emplace(
        scope.first, context_->storage->InternString(base::StringView(
                         scope.second.c_str(), scope.second.length())));
    auto scope_counter_str =
        vulkan_driver_memory_counter_str + "." + scope.second;
    scope_counter_string_map_.emplace(
        scope.first,
        context_->storage->InternString(base::StringView(
            scope_counter_str.c_str(), scope_counter_str.length())));
  }
}

StringId VulkanMemoryTracker::FindSourceString(
    SourceStringId source) {
  StringId res = kNullStringId;
  auto it = source_string_map_.find(source);
  if (it == source_string_map_.end()) {
    context_->storage->IncrementStats(
        stats::vulkan_allocations_invalid_string_id);
    return res;
  }
  res = it->second;
  return res;
}

StringId VulkanMemoryTracker::FindOperationString(SourceStringId type) {
  StringId res = kNullStringId;
  auto it = operation_string_map_.find(type);
  if (it == operation_string_map_.end()) {
    context_->storage->IncrementStats(
        stats::vulkan_allocations_invalid_string_id);
    return res;
  }
  res = it->second;
  return res;
}

StringId VulkanMemoryTracker::FindAllocationScopeString(SourceStringId scope) {
  StringId res = kNullStringId;
  auto it = scope_string_map_.find(scope);
  if (it == scope_string_map_.end()) {
    context_->storage->IncrementStats(
        stats::vulkan_allocations_invalid_string_id);
    return res;
  }
  res = it->second;
  return res;
}

StringId VulkanMemoryTracker::FindAllocationScopeCounterString(
    SourceStringId scope) {
  StringId res = kNullStringId;
  auto it = scope_counter_string_map_.find(scope);
  if (it == scope_counter_string_map_.end()) {
    context_->storage->IncrementStats(
        stats::vulkan_allocations_invalid_string_id);
    return res;
  }
  res = it->second;
  return res;
}

StringId VulkanMemoryTracker::FindMemoryTypeCounterString(
    SourceStringId memory_type) {
  StringId res = kNullStringId;
  auto it = memory_type_counter_string_map_.find(memory_type);
  if (it == memory_type_counter_string_map_.end()) {
    auto type_counter_str =
        vulkan_device_memory_counter_str + "." + std::to_string(memory_type);
    res = context_->storage->InternString(
        base::StringView(type_counter_str.c_str(), type_counter_str.length()));
    memory_type_counter_string_map_.emplace(memory_type, res);
    return res;
  }
  res = it->second;
  return res;
}

}  // namespace trace_processor
}  // namespace perfetto
