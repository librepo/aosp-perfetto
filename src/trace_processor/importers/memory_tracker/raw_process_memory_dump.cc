/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "perfetto/ext/trace_processor/importers/memory_tracker/raw_process_memory_dump.h"

#include <inttypes.h>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <sstream>

namespace perfetto {
namespace trace_processor {

namespace {

std::string GetSharedGlobalAllocatorDumpName(
    const MemoryAllocatorDumpGuid& guid) {
  return "global/" + guid.ToString();
}

template <typename T, typename... Args>
std::unique_ptr<T> make_unique_helper(Args&&... args) {
  return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

}  // namespace

RawProcessMemoryDump::RawProcessMemoryDump(LevelOfDetail level_of_detail)
    : level_of_detail_(level_of_detail), process_token_(CreateProcessToken()) {}

RawProcessMemoryDump::RawProcessMemoryDump(RawProcessMemoryDump&&) = default;
RawProcessMemoryDump::~RawProcessMemoryDump() = default;
RawProcessMemoryDump& RawProcessMemoryDump::operator=(RawProcessMemoryDump&&) =
    default;

RawAllocatorDump* RawProcessMemoryDump::CreateAllocatorDump(
    const std::string& absolute_name) {
  return AddAllocatorDumpInternal(make_unique_helper<RawAllocatorDump>(
      absolute_name, level_of_detail_, GetDumpId(absolute_name)));
}

RawAllocatorDump* RawProcessMemoryDump::CreateAllocatorDump(
    const std::string& absolute_name,
    const MemoryAllocatorDumpGuid& guid) {
  return AddAllocatorDumpInternal(make_unique_helper<RawAllocatorDump>(
      absolute_name, level_of_detail_, guid));
}

RawAllocatorDump* RawProcessMemoryDump::AddAllocatorDumpInternal(
    std::unique_ptr<RawAllocatorDump> mad) {
  auto insertion_result = allocator_dumps_.insert(
      std::make_pair(mad->absolute_name(), std::move(mad)));
  RawAllocatorDump* inserted_mad = insertion_result.first->second.get();

  return inserted_mad;
}

RawAllocatorDump* RawProcessMemoryDump::CreateWeakSharedGlobalAllocatorDump(
    const MemoryAllocatorDumpGuid& guid) {
  RawAllocatorDump* mad = GetSharedGlobalAllocatorDump(guid);

  if (mad)
    return mad;
  mad = CreateAllocatorDump(GetSharedGlobalAllocatorDumpName(guid), guid);
  mad->set_weak(true);
  return mad;
}

RawAllocatorDump* RawProcessMemoryDump::GetAllocatorDump(
    const std::string& absolute_name) const {
  auto it = allocator_dumps_.find(absolute_name);
  if (it != allocator_dumps_.end())
    return it->second.get();
  return nullptr;
}

MemoryAllocatorDumpGuid RawProcessMemoryDump::GetDumpId(
    const std::string& absolute_name) {
  std::stringstream str;
  str << process_token_ << ":" << absolute_name;
  return MemoryAllocatorDumpGuid(str.str());
}

RawAllocatorDump* RawProcessMemoryDump::GetSharedGlobalAllocatorDump(
    const MemoryAllocatorDumpGuid& guid) const {
  return GetAllocatorDump(GetSharedGlobalAllocatorDumpName(guid));
}

RawAllocatorDump* RawProcessMemoryDump::CreateSharedGlobalAllocatorDump(
    const MemoryAllocatorDumpGuid& guid) {
  // A shared allocator dump can be shared within a process and the guid could
  // have been created already.
  RawAllocatorDump* mad = GetSharedGlobalAllocatorDump(guid);
  if (mad) {
    // The weak flag is cleared because this method should create a non-weak
    // dump.
    mad->set_weak(false);
    return mad;
  }
  return CreateAllocatorDump(GetSharedGlobalAllocatorDumpName(guid), guid);
}

void RawProcessMemoryDump::Clear() {
  allocator_dumps_.clear();
  allocator_dumps_edges_.clear();
}

void RawProcessMemoryDump::AddOwnershipEdge(
    const MemoryAllocatorDumpGuid& source,
    const MemoryAllocatorDumpGuid& target,
    int importance) {
  // This will either override an existing edge or create a new one.
  auto it = allocator_dumps_edges_.find(source);
  int max_importance = importance;
  if (it != allocator_dumps_edges_.end()) {
    max_importance = std::max(importance, it->second->importance);
  }
  allocator_dumps_edges_[source] = make_unique_helper<AllocatorDumpEdge>(
      source, target, max_importance, false /* overridable */);
}

void RawProcessMemoryDump::AddOwnershipEdge(
    const MemoryAllocatorDumpGuid& source,
    const MemoryAllocatorDumpGuid& target) {
  AddOwnershipEdge(source, target, 0 /* importance */);
}

void RawProcessMemoryDump::AddOverridableOwnershipEdge(
    const MemoryAllocatorDumpGuid& source,
    const MemoryAllocatorDumpGuid& target,
    int importance) {
  if (allocator_dumps_edges_.count(source) == 0) {
    allocator_dumps_edges_[source] = make_unique_helper<AllocatorDumpEdge>(
        source, target, importance, true /* overridable */);
  }
}

void RawProcessMemoryDump::AddSuballocation(
    const MemoryAllocatorDumpGuid& source,
    const std::string& target_node_name) {
  // Do not create new dumps for suballocations in background mode.
  if (level_of_detail_ == LevelOfDetail::BACKGROUND)
    return;

  std::string child_mad_name = target_node_name + "/__" + source.ToString();
  RawAllocatorDump* target_child_mad = CreateAllocatorDump(child_mad_name);
  AddOwnershipEdge(source, target_child_mad->guid());
}

std::string RawProcessMemoryDump::CreateProcessToken() const {
  std::hash<int> hasher;
  uint64_t hash = static_cast<uint64_t>(hasher(std::rand()));
  std::stringstream str;
  str << std::hex << hash;
  return str.str();
}

}  // namespace trace_processor
}  // namespace perfetto
