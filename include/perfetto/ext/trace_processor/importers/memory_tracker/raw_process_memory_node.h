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
#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_IMPORTERS_MEMORY_TRACKER_RAW_PROCESS_MEMORY_NODE_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_IMPORTERS_MEMORY_TRACKER_RAW_PROCESS_MEMORY_NODE_H_

#include <stdint.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "perfetto/base/export.h"
#include "perfetto/ext/trace_processor/importers/memory_tracker/memory_allocator_node_guid.h"
#include "perfetto/ext/trace_processor/importers/memory_tracker/memory_graph_edge.h"
#include "perfetto/ext/trace_processor/importers/memory_tracker/raw_memory_graph_node.h"

namespace perfetto {
namespace trace_processor {

// ProcessMemoryNode is as a strongly typed container which holds the nodes
// produced by the MemoryNodeProvider(s) for a specific process.
class PERFETTO_EXPORT RawProcessMemoryNode {
 public:
  // Maps allocator nodes absolute names (allocator_name/heap/subheap) to
  // MemoryAllocatorNode instances.
  using MemoryNodesMap =
      std::map<std::string, std::unique_ptr<RawMemoryGraphNode>>;

  // Stores allocator node edges indexed by source allocator node GUID.
  using AllocatorNodeEdgesMap =
      std::map<MemoryAllocatorNodeGuid, std::unique_ptr<MemoryGraphEdge>>;

  explicit RawProcessMemoryNode(LevelOfDetail level_of_detail);
  RawProcessMemoryNode(RawProcessMemoryNode&&);
  ~RawProcessMemoryNode();
  RawProcessMemoryNode& operator=(RawProcessMemoryNode&&);

  // Creates a new MemoryAllocatorNode with the given name and returns the
  // empty object back to the caller.
  // Arguments:
  //   absolute_name: a name that uniquely identifies allocator nodes produced
  //       by this provider. It is possible to specify nesting by using a
  //       path-like string (e.g., v8/isolate1/heap1, v8/isolate1/heap2).
  //       Leading or trailing slashes are not allowed.
  //   guid: an optional identifier, unique among all processes within the
  //       scope of a global node. This is only relevant when using
  //       AddOwnershipEdge() to express memory sharing. If omitted,
  //       it will be automatically generated.
  // ProcessMemoryNode handles the memory ownership of its MemoryAllocatorNodes.
  RawMemoryGraphNode* CreateAllocatorNode(const std::string& absolute_name);

  RawMemoryGraphNode* CreateAllocatorNode(
      const std::string& absolute_name,
      std::vector<RawMemoryGraphNode::MemoryNodeEntry>&& entries);

  RawMemoryGraphNode* CreateAllocatorNode(const std::string& absolute_name,
                                          const MemoryAllocatorNodeGuid& guid);

  // Looks up a MemoryAllocatorNode given its allocator and heap names, or
  // nullptr if not found.
  RawMemoryGraphNode* GetAllocatorNode(const std::string& absolute_name) const;

  // Creates a shared MemoryAllocatorNode, to express cross-process sharing.
  // Shared allocator nodes are allowed to have duplicate guids within the
  // global scope, in order to reference the same node from multiple processes.
  // See the design doc goo.gl/keU6Bf for reference usage patterns.
  RawMemoryGraphNode* CreateSharedGlobalAllocatorNode(
      const MemoryAllocatorNodeGuid& guid);

  // Creates a shared MemoryAllocatorNode as CreateSharedGlobalAllocatorNode,
  // but with a WEAK flag. A weak node will be discarded unless a non-weak node
  // is created using CreateSharedGlobalAllocatorNode by at least one process.
  // The WEAK flag does not apply if a non-weak node with the same GUID already
  // exists or is created later. All owners and children of the discarded node
  // will also be discarded transitively.
  RawMemoryGraphNode* CreateWeakSharedGlobalAllocatorNode(
      const MemoryAllocatorNodeGuid& guid);

  // Looks up a shared MemoryAllocatorNode given its guid.
  RawMemoryGraphNode* GetSharedGlobalAllocatorNode(
      const MemoryAllocatorNodeGuid& guid) const;

  // Returns the map of the MemoryAllocatorNodes added to this node.
  const MemoryNodesMap& allocator_nodes() const { return allocator_nodes_; }

  // Adds an ownership relationship between two MemoryAllocatorNode(s) with the
  // semantics: |source| owns |target|, and has the effect of attributing
  // the memory usage of |target| to |source|. |importance| is optional and
  // relevant only for the cases of co-ownership, where it acts as a z-index:
  // the owner with the highest importance will be attributed |target|'s memory.
  // If an edge is present, its importance will not be updated unless
  // |importance| is larger.
  void AddOwnershipEdge(const MemoryAllocatorNodeGuid& source,
                        const MemoryAllocatorNodeGuid& target,
                        int importance);
  void AddOwnershipEdge(const MemoryAllocatorNodeGuid& source,
                        const MemoryAllocatorNodeGuid& target);

  // Utility method to add a suballocation relationship with the following
  // semantics: |source| is suballocated from |target_node_name|.
  // This creates a child node of |target_node_name| and adds an ownership edge
  // between |source| and the new child node. As a result, the UI will not
  // account the memory of |source| in the target node.
  void AddSuballocation(const MemoryAllocatorNodeGuid& source,
                        const std::string& target_node_name);

  // Removes all the MemoryAllocatorNode(s) contained in this instance. This
  // ProcessMemoryNode can be safely reused as if it was new once this returns.
  void Clear();

  // Adds edges that can be overriden by a later or earlier call to
  // AddOwnershipEdge() with the same source and target with a different
  // |importance| value.
  void AddOverridableOwnershipEdge(const MemoryAllocatorNodeGuid& source,
                                   const MemoryAllocatorNodeGuid& target,
                                   int importance);

  const AllocatorNodeEdgesMap& allocator_nodes_edges() const {
    return allocator_nodes_edges_;
  }

  const LevelOfDetail& node_args() const { return level_of_detail_; }

 private:
  RawMemoryGraphNode* AddAllocatorNodeInternal(
      std::unique_ptr<RawMemoryGraphNode> mad);

  // Returns the Guid of the node for the given |absolute_name| for
  // for the given process' token. |process_token| is used to disambiguate GUIDs
  // derived from the same name under different processes.
  MemoryAllocatorNodeGuid GetNodeId(const std::string& absolute_name);

  std::string CreateProcessToken() const;

  LevelOfDetail level_of_detail_;

  // Keeps track of relationships between MemoryAllocatorNode(s).
  AllocatorNodeEdgesMap allocator_nodes_edges_;

  // Level of detail of the current node.
  MemoryNodesMap allocator_nodes_;

  // A per-process token, valid throughout all the lifetime of the current
  // process, used to disambiguate nodes with the same name generated in
  // different processes.
  std::string process_token_;

  // This class is uncopyable and unassignable.
  RawProcessMemoryNode(const RawProcessMemoryNode&) = delete;
  RawProcessMemoryNode& operator=(const RawProcessMemoryNode&) = delete;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_IMPORTERS_MEMORY_TRACKER_RAW_PROCESS_MEMORY_NODE_H_
