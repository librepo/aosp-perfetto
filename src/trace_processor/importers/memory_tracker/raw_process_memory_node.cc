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

#include "perfetto/ext/trace_processor/importers/memory_tracker/raw_process_memory_node.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include <functional>
#include <memory>

#include "perfetto/base/logging.h"

namespace perfetto {
namespace trace_processor {

namespace {

std::string GetSharedGlobalAllocatorNodeName(
    const MemoryAllocatorNodeGuid& guid) {
  return "global/" + guid.ToString();
}

template <typename T, typename... Args>
std::unique_ptr<T> make_unique_helper(Args&&... args) {
  return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

}  // namespace

RawProcessMemoryNode::RawProcessMemoryNode(LevelOfDetail level_of_detail)
    : level_of_detail_(level_of_detail), process_token_(CreateProcessToken()) {}

RawProcessMemoryNode::RawProcessMemoryNode(RawProcessMemoryNode&&) = default;
RawProcessMemoryNode::~RawProcessMemoryNode() = default;
RawProcessMemoryNode& RawProcessMemoryNode::operator=(RawProcessMemoryNode&&) =
    default;

RawMemoryGraphNode* RawProcessMemoryNode::CreateAllocatorNode(
    const std::string& absolute_name) {
  return AddAllocatorNodeInternal(make_unique_helper<RawMemoryGraphNode>(
      absolute_name, level_of_detail_, GetNodeId(absolute_name)));
}

RawMemoryGraphNode* RawProcessMemoryNode::CreateAllocatorNode(
    const std::string& absolute_name,
    std::vector<RawMemoryGraphNode::MemoryNodeEntry>&& entries) {
  return AddAllocatorNodeInternal(make_unique_helper<RawMemoryGraphNode>(
      absolute_name, level_of_detail_, GetNodeId(absolute_name),
      std::move(entries)));
}

RawMemoryGraphNode* RawProcessMemoryNode::CreateAllocatorNode(
    const std::string& absolute_name,
    const MemoryAllocatorNodeGuid& guid) {
  return AddAllocatorNodeInternal(make_unique_helper<RawMemoryGraphNode>(
      absolute_name, level_of_detail_, guid));
}

RawMemoryGraphNode* RawProcessMemoryNode::AddAllocatorNodeInternal(
    std::unique_ptr<RawMemoryGraphNode> mad) {
  auto insertion_result = allocator_nodes_.insert(
      std::make_pair(mad->absolute_name(), std::move(mad)));
  RawMemoryGraphNode* inserted_mad = insertion_result.first->second.get();

  return inserted_mad;
}

RawMemoryGraphNode* RawProcessMemoryNode::CreateWeakSharedGlobalAllocatorNode(
    const MemoryAllocatorNodeGuid& guid) {
  RawMemoryGraphNode* mad = GetSharedGlobalAllocatorNode(guid);

  if (mad)
    return mad;
  mad = CreateAllocatorNode(GetSharedGlobalAllocatorNodeName(guid), guid);
  mad->set_weak(true);
  return mad;
}

RawMemoryGraphNode* RawProcessMemoryNode::GetAllocatorNode(
    const std::string& absolute_name) const {
  auto it = allocator_nodes_.find(absolute_name);
  if (it != allocator_nodes_.end())
    return it->second.get();
  return nullptr;
}

MemoryAllocatorNodeGuid RawProcessMemoryNode::GetNodeId(
    const std::string& absolute_name) {
  return MemoryAllocatorNodeGuid(process_token_ + ":" + absolute_name);
}

RawMemoryGraphNode* RawProcessMemoryNode::GetSharedGlobalAllocatorNode(
    const MemoryAllocatorNodeGuid& guid) const {
  return GetAllocatorNode(GetSharedGlobalAllocatorNodeName(guid));
}

RawMemoryGraphNode* RawProcessMemoryNode::CreateSharedGlobalAllocatorNode(
    const MemoryAllocatorNodeGuid& guid) {
  // A shared allocator node can be shared within a process and the guid could
  // have been created already.
  RawMemoryGraphNode* mad = GetSharedGlobalAllocatorNode(guid);
  if (mad) {
    // The weak flag is cleared because this method should create a non-weak
    // node.
    mad->set_weak(false);
    return mad;
  }
  return CreateAllocatorNode(GetSharedGlobalAllocatorNodeName(guid), guid);
}

void RawProcessMemoryNode::Clear() {
  allocator_nodes_.clear();
  allocator_nodes_edges_.clear();
}

void RawProcessMemoryNode::AddOwnershipEdge(
    const MemoryAllocatorNodeGuid& source,
    const MemoryAllocatorNodeGuid& target,
    int importance) {
  // This will either override an existing edge or create a new one.
  auto it = allocator_nodes_edges_.find(source);
  int max_importance = importance;
  if (it != allocator_nodes_edges_.end()) {
    max_importance = std::max(importance, it->second->importance);
  }
  allocator_nodes_edges_[source] = make_unique_helper<MemoryGraphEdge>(
      source, target, max_importance, false /* overridable */);
}

void RawProcessMemoryNode::AddOwnershipEdge(
    const MemoryAllocatorNodeGuid& source,
    const MemoryAllocatorNodeGuid& target) {
  AddOwnershipEdge(source, target, 0 /* importance */);
}

void RawProcessMemoryNode::AddOverridableOwnershipEdge(
    const MemoryAllocatorNodeGuid& source,
    const MemoryAllocatorNodeGuid& target,
    int importance) {
  if (allocator_nodes_edges_.count(source) == 0) {
    allocator_nodes_edges_[source] = make_unique_helper<MemoryGraphEdge>(
        source, target, importance, true /* overridable */);
  }
}

void RawProcessMemoryNode::AddSuballocation(
    const MemoryAllocatorNodeGuid& source,
    const std::string& target_node_name) {
  // Do not create new nodes for suballocations in background mode.
  if (level_of_detail_ == LevelOfDetail::BACKGROUND)
    return;

  std::string child_mad_name = target_node_name + "/__" + source.ToString();
  RawMemoryGraphNode* target_child_mad = CreateAllocatorNode(child_mad_name);
  AddOwnershipEdge(source, target_child_mad->guid());
}

std::string RawProcessMemoryNode::CreateProcessToken() const {
  std::hash<int> hasher;
  uint64_t hash = static_cast<uint64_t>(hasher(std::rand()));
  size_t max_size = 19;  // Max uint64 is 0xFFFFFFFFFFFFFFFF + 1 for null byte.
  std::string buf;
  buf.resize(max_size);
  auto final_size = snprintf(&buf[0], max_size, "%lx", hash);
  PERFETTO_DCHECK(final_size >= 0);
  buf.resize(static_cast<size_t>(final_size));  // Cuts off the final null byte.
  return buf;
}

}  // namespace trace_processor
}  // namespace perfetto
