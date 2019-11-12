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
      vulkan_driver_memory_counter_str_("vulkan.mem.driver.scope."),
      vulkan_device_memory_counter_str_("vulkan.mem.device.memory.type.") {
  SetupSourceAndTypeInternedStrings();
}

void VulkanMemoryTracker::SetupSourceAndTypeInternedStrings() {
  std::unordered_map<protos::pbzero::VulkanMemoryEvent::Source, std::string,
                     ProtoEnumHasher>
      event_sources({
          {protos::pbzero::VulkanMemoryEvent::SOURCE_UNSPECIFIED,
           "UNSPECIFIED"},
          {protos::pbzero::VulkanMemoryEvent::SOURCE_DRIVER, "DRIVER"},
          {protos::pbzero::VulkanMemoryEvent::SOURCE_DEVICE, "DEVICE"},
          {protos::pbzero::VulkanMemoryEvent::SOURCE_DEVICE_MEMORY,
           "GPU_DEVICE_MEMORY"},
          {protos::pbzero::VulkanMemoryEvent::SOURCE_BUFFER, "GPU_BUFFER"},
          {protos::pbzero::VulkanMemoryEvent::SOURCE_IMAGE, "GPU_IMAGE"},
      });
  for (const auto& source : event_sources) {
    source_string_map_.emplace(
        source.first, context_->storage->InternString(base::StringView(
                          source.second.c_str(), source.second.length())));
  }

  std::unordered_map<protos::pbzero::VulkanMemoryEvent::Operation, std::string,
                     ProtoEnumHasher>
      event_ops({
          {protos::pbzero::VulkanMemoryEvent::OP_UNSPECIFIED, "UNSPECIFIED"},
          {protos::pbzero::VulkanMemoryEvent::OP_CREATE, "CREATE"},
          {protos::pbzero::VulkanMemoryEvent::OP_DESTROY, "DESTROY"},
          {protos::pbzero::VulkanMemoryEvent::OP_BIND, "BIND"},
          {protos::pbzero::VulkanMemoryEvent::OP_DESTROY_BOUND,
           "DESTROY_BOUND"},
          {protos::pbzero::VulkanMemoryEvent::OP_ANNOTATIONS, "ANNOTATIONS"},
      });
  for (const auto& type : event_ops) {
    operation_string_map_.emplace(
        type.first, context_->storage->InternString(base::StringView(
                        type.second.c_str(), type.second.length())));
  }

  std::unordered_map<protos::pbzero::VulkanMemoryEvent::AllocationScope,
                     std::string, ProtoEnumHasher>
      scope_strings({
          {protos::pbzero::VulkanMemoryEvent::SCOPE_UNSPECIFIED, "UNSPECIFIED"},
          {protos::pbzero::VulkanMemoryEvent::SCOPE_COMMAND, "COMMAND"},
          {protos::pbzero::VulkanMemoryEvent::SCOPE_OBJECT, "OBJECT"},
          {protos::pbzero::VulkanMemoryEvent::SCOPE_CACHE, "CACHE"},
          {protos::pbzero::VulkanMemoryEvent::SCOPE_DEVICE, "DEVICE"},
          {protos::pbzero::VulkanMemoryEvent::SCOPE_INSTANCE, "INSTANCE"},
      });
  for (const auto& scope : scope_strings) {
    scope_string_map_.emplace(
        scope.first, context_->storage->InternString(base::StringView(
                         scope.second.c_str(), scope.second.length())));
    auto scope_counter_str =
        vulkan_driver_memory_counter_str_ + "." + scope.second;
    scope_counter_string_map_.emplace(
        scope.first,
        context_->storage->InternString(base::StringView(
            scope_counter_str.c_str(), scope_counter_str.length())));
  }
}

StringId VulkanMemoryTracker::FindSourceString(
    protos::pbzero::VulkanMemoryEvent::Source source) {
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

StringId VulkanMemoryTracker::FindOperationString(
    protos::pbzero::VulkanMemoryEvent::Operation operation) {
  StringId res = kNullStringId;
  auto it = operation_string_map_.find(operation);
  if (it == operation_string_map_.end()) {
    context_->storage->IncrementStats(
        stats::vulkan_allocations_invalid_string_id);
    return res;
  }
  res = it->second;
  return res;
}

StringId VulkanMemoryTracker::FindAllocationScopeString(
    protos::pbzero::VulkanMemoryEvent::AllocationScope scope) {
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
    protos::pbzero::VulkanMemoryEvent::AllocationScope scope) {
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
    uint32_t memory_type) {
  StringId res = kNullStringId;
  auto it = memory_type_counter_string_map_.find(memory_type);
  if (it == memory_type_counter_string_map_.end()) {
    auto type_counter_str =
        vulkan_device_memory_counter_str_ + "." + std::to_string(memory_type);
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
