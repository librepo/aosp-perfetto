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

#include <stddef.h>
#include <unordered_map>

#include "perfetto/base/build_config.h"
#include "test/gtest_and_gmock.h"

#define IS_POSIX_OS()                         \
  (PERFETTO_BUILDFLAG(PERFETTO_OS_LINUX) ||   \
   PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID) || \
   PERFETTO_BUILDFLAG(PERFETTO_OS_MACOSX))

#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
#include <windows.h>
#include "winbase.h"
#elif IS_POSIX_OS()
#include <sys/mman.h>
#endif

namespace perfetto {
namespace trace_processor {

namespace {

const LevelOfDetail kLevelOfDetail = LevelOfDetail::DETAILED;

}  // namespace

TEST(RawProcessMemoryNodeTest, MoveConstructor) {
  RawProcessMemoryNode pmd1 = RawProcessMemoryNode(kLevelOfDetail);
  pmd1.CreateAllocatorNode("mad1");
  pmd1.CreateAllocatorNode("mad2");
  pmd1.AddOwnershipEdge(MemoryAllocatorNodeGuid(42),
                        MemoryAllocatorNodeGuid(4242));

  RawProcessMemoryNode pmd2(std::move(pmd1));

  EXPECT_EQ(1u, pmd2.allocator_nodes().count("mad1"));
  EXPECT_EQ(1u, pmd2.allocator_nodes().count("mad2"));
  EXPECT_EQ(LevelOfDetail::DETAILED, pmd2.node_args());
  EXPECT_EQ(1u, pmd2.allocator_nodes_edges().size());
}

TEST(RawProcessMemoryNodeTest, MoveAssignment) {
  RawProcessMemoryNode pmd1 = RawProcessMemoryNode(kLevelOfDetail);
  pmd1.CreateAllocatorNode("mad1");
  pmd1.CreateAllocatorNode("mad2");
  pmd1.AddOwnershipEdge(MemoryAllocatorNodeGuid(42),
                        MemoryAllocatorNodeGuid(4242));

  RawProcessMemoryNode pmd2(LevelOfDetail::BACKGROUND);
  pmd2.CreateAllocatorNode("malloc");

  pmd2 = std::move(pmd1);
  EXPECT_EQ(1u, pmd2.allocator_nodes().count("mad1"));
  EXPECT_EQ(1u, pmd2.allocator_nodes().count("mad2"));
  EXPECT_EQ(0u, pmd2.allocator_nodes().count("mad3"));
  EXPECT_EQ(LevelOfDetail::DETAILED, pmd2.node_args());
  EXPECT_EQ(1u, pmd2.allocator_nodes_edges().size());
}

TEST(RawProcessMemoryNodeTest, Clear) {
  std::unique_ptr<RawProcessMemoryNode> pmd1(
      new RawProcessMemoryNode(kLevelOfDetail));
  pmd1->CreateAllocatorNode("mad1");
  pmd1->CreateAllocatorNode("mad2");
  ASSERT_FALSE(pmd1->allocator_nodes().empty());

  pmd1->AddOwnershipEdge(MemoryAllocatorNodeGuid(42),
                         MemoryAllocatorNodeGuid(4242));

  MemoryAllocatorNodeGuid shared_mad_guid1(1);
  MemoryAllocatorNodeGuid shared_mad_guid2(2);
  pmd1->CreateSharedGlobalAllocatorNode(shared_mad_guid1);
  pmd1->CreateSharedGlobalAllocatorNode(shared_mad_guid2);

  pmd1->Clear();
  ASSERT_TRUE(pmd1->allocator_nodes().empty());
  ASSERT_TRUE(pmd1->allocator_nodes_edges().empty());
  ASSERT_EQ(nullptr, pmd1->GetAllocatorNode("mad1"));
  ASSERT_EQ(nullptr, pmd1->GetAllocatorNode("mad2"));
  ASSERT_EQ(nullptr, pmd1->GetSharedGlobalAllocatorNode(shared_mad_guid1));
  ASSERT_EQ(nullptr, pmd1->GetSharedGlobalAllocatorNode(shared_mad_guid2));

  // Check that the pmd can be reused and behaves as expected.
  auto* mad1 = pmd1->CreateAllocatorNode("mad1");
  auto* mad3 = pmd1->CreateAllocatorNode("mad3");
  auto* shared_mad1 = pmd1->CreateSharedGlobalAllocatorNode(shared_mad_guid1);
  auto* shared_mad2 =
      pmd1->CreateWeakSharedGlobalAllocatorNode(shared_mad_guid2);
  ASSERT_EQ(4u, pmd1->allocator_nodes().size());
  ASSERT_EQ(mad1, pmd1->GetAllocatorNode("mad1"));
  ASSERT_EQ(nullptr, pmd1->GetAllocatorNode("mad2"));
  ASSERT_EQ(mad3, pmd1->GetAllocatorNode("mad3"));
  ASSERT_EQ(shared_mad1, pmd1->GetSharedGlobalAllocatorNode(shared_mad_guid1));
  ASSERT_EQ(false, shared_mad1->is_weak());
  ASSERT_EQ(shared_mad2, pmd1->GetSharedGlobalAllocatorNode(shared_mad_guid2));
  ASSERT_EQ(true, shared_mad2->is_weak());

  pmd1.reset();
}

TEST(RawProcessMemoryNodeTest, OverrideOwnershipEdge) {
  std::unique_ptr<RawProcessMemoryNode> pmd(
      new RawProcessMemoryNode(kLevelOfDetail));

  auto* shm_node1 = pmd->CreateAllocatorNode("shared_mem/seg1");
  auto* shm_node2 = pmd->CreateAllocatorNode("shared_mem/seg2");
  auto* shm_node3 = pmd->CreateAllocatorNode("shared_mem/seg3");
  auto* shm_node4 = pmd->CreateAllocatorNode("shared_mem/seg4");

  // Create one allocation with an auto-assigned guid and mark it as a
  // suballocation of "fakealloc/allocated_objects".
  auto* child1_node = pmd->CreateAllocatorNode("shared_mem/child/seg1");
  pmd->AddOverridableOwnershipEdge(child1_node->guid(), shm_node1->guid(),
                                   0 /* importance */);
  auto* child2_node = pmd->CreateAllocatorNode("shared_mem/child/seg2");
  pmd->AddOwnershipEdge(child2_node->guid(), shm_node2->guid(),
                        3 /* importance */);
  MemoryAllocatorNodeGuid shared_mad_guid(1);
  pmd->CreateSharedGlobalAllocatorNode(shared_mad_guid);
  pmd->AddOverridableOwnershipEdge(shm_node3->guid(), shared_mad_guid,
                                   0 /* importance */);
  auto* child4_node = pmd->CreateAllocatorNode("shared_mem/child/seg4");
  pmd->AddOverridableOwnershipEdge(child4_node->guid(), shm_node4->guid(),
                                   4 /* importance */);

  const RawProcessMemoryNode::AllocatorNodeEdgesMap& edges =
      pmd->allocator_nodes_edges();
  EXPECT_EQ(4u, edges.size());
  EXPECT_EQ(shm_node1->guid(), edges.find(child1_node->guid())->second->target);
  EXPECT_EQ(0, edges.find(child1_node->guid())->second->importance);
  EXPECT_TRUE(edges.find(child1_node->guid())->second->overridable);
  EXPECT_EQ(shm_node2->guid(), edges.find(child2_node->guid())->second->target);
  EXPECT_EQ(3, edges.find(child2_node->guid())->second->importance);
  EXPECT_FALSE(edges.find(child2_node->guid())->second->overridable);
  EXPECT_EQ(shared_mad_guid, edges.find(shm_node3->guid())->second->target);
  EXPECT_EQ(0, edges.find(shm_node3->guid())->second->importance);
  EXPECT_TRUE(edges.find(shm_node3->guid())->second->overridable);
  EXPECT_EQ(shm_node4->guid(), edges.find(child4_node->guid())->second->target);
  EXPECT_EQ(4, edges.find(child4_node->guid())->second->importance);
  EXPECT_TRUE(edges.find(child4_node->guid())->second->overridable);

  // These should override old edges:
  pmd->AddOwnershipEdge(child1_node->guid(), shm_node1->guid(),
                        1 /* importance */);
  pmd->AddOwnershipEdge(shm_node3->guid(), shared_mad_guid, 2 /* importance */);
  // This should not change the old edges.
  pmd->AddOverridableOwnershipEdge(child2_node->guid(), shm_node2->guid(),
                                   0 /* importance */);
  pmd->AddOwnershipEdge(child4_node->guid(), shm_node4->guid(),
                        0 /* importance */);

  EXPECT_EQ(4u, edges.size());
  EXPECT_EQ(shm_node1->guid(), edges.find(child1_node->guid())->second->target);
  EXPECT_EQ(1, edges.find(child1_node->guid())->second->importance);
  EXPECT_FALSE(edges.find(child1_node->guid())->second->overridable);
  EXPECT_EQ(shm_node2->guid(), edges.find(child2_node->guid())->second->target);
  EXPECT_EQ(3, edges.find(child2_node->guid())->second->importance);
  EXPECT_FALSE(edges.find(child2_node->guid())->second->overridable);
  EXPECT_EQ(shared_mad_guid, edges.find(shm_node3->guid())->second->target);
  EXPECT_EQ(2, edges.find(shm_node3->guid())->second->importance);
  EXPECT_FALSE(edges.find(shm_node3->guid())->second->overridable);
  EXPECT_EQ(shm_node4->guid(), edges.find(child4_node->guid())->second->target);
  EXPECT_EQ(4, edges.find(child4_node->guid())->second->importance);
  EXPECT_FALSE(edges.find(child4_node->guid())->second->overridable);
}

TEST(RawProcessMemoryNodeTest, Suballocations) {
  std::unique_ptr<RawProcessMemoryNode> pmd(
      new RawProcessMemoryNode(kLevelOfDetail));
  const std::string allocator_node_name = "fakealloc/allocated_objects";
  pmd->CreateAllocatorNode(allocator_node_name);

  // Create one allocation with an auto-assigned guid and mark it as a
  // suballocation of "fakealloc/allocated_objects".
  auto* pic1_node = pmd->CreateAllocatorNode("picturemanager/picture1");
  pmd->AddSuballocation(pic1_node->guid(), allocator_node_name);

  // Same here, but this time create an allocation with an explicit guid.
  auto* pic2_node = pmd->CreateAllocatorNode("picturemanager/picture2",
                                             MemoryAllocatorNodeGuid(0x42));
  pmd->AddSuballocation(pic2_node->guid(), allocator_node_name);

  // Now check that AddSuballocation() has created anonymous child nodes under
  // "fakealloc/allocated_objects".
  auto anon_node_1_it = pmd->allocator_nodes().find(
      allocator_node_name + "/__" + pic1_node->guid().ToString());
  ASSERT_NE(pmd->allocator_nodes().end(), anon_node_1_it);

  auto anon_node_2_it =
      pmd->allocator_nodes().find(allocator_node_name + "/__42");
  ASSERT_NE(pmd->allocator_nodes().end(), anon_node_2_it);

  // Finally check that AddSuballocation() has created also the
  // edges between the pictures and the anonymous allocator child nodes.
  bool found_edge[2]{false, false};
  for (const auto& e : pmd->allocator_nodes_edges()) {
    found_edge[0] |= (e.first == pic1_node->guid() &&
                      e.second->target == anon_node_1_it->second->guid());
    found_edge[1] |= (e.first == pic2_node->guid() &&
                      e.second->target == anon_node_2_it->second->guid());
  }
  ASSERT_TRUE(found_edge[0]);
  ASSERT_TRUE(found_edge[1]);

  pmd.reset();
}

TEST(RawProcessMemoryNodeTest, GlobalAllocatorNodeTest) {
  std::unique_ptr<RawProcessMemoryNode> pmd(
      new RawProcessMemoryNode(kLevelOfDetail));
  MemoryAllocatorNodeGuid shared_mad_guid(1);
  auto* shared_mad1 = pmd->CreateWeakSharedGlobalAllocatorNode(shared_mad_guid);
  ASSERT_EQ(shared_mad_guid, shared_mad1->guid());
  ASSERT_EQ(true, shared_mad1->is_weak());

  auto* shared_mad2 = pmd->GetSharedGlobalAllocatorNode(shared_mad_guid);
  ASSERT_EQ(shared_mad1, shared_mad2);
  ASSERT_EQ(true, shared_mad1->is_weak());

  auto* shared_mad3 = pmd->CreateWeakSharedGlobalAllocatorNode(shared_mad_guid);
  ASSERT_EQ(shared_mad1, shared_mad3);
  ASSERT_EQ(true, shared_mad1->is_weak());

  auto* shared_mad4 = pmd->CreateSharedGlobalAllocatorNode(shared_mad_guid);
  ASSERT_EQ(shared_mad1, shared_mad4);
  ASSERT_EQ(false, shared_mad1->is_weak());

  auto* shared_mad5 = pmd->CreateWeakSharedGlobalAllocatorNode(shared_mad_guid);
  ASSERT_EQ(shared_mad1, shared_mad5);
  ASSERT_EQ(false, shared_mad1->is_weak());
}

}  // namespace trace_processor
}  // namespace perfetto
