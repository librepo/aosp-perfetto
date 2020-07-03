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

TEST(RawProcessMemoryDumpTest, MoveConstructor) {
  RawProcessMemoryDump pmd1 = RawProcessMemoryDump(kLevelOfDetail);
  pmd1.CreateAllocatorDump("mad1");
  pmd1.CreateAllocatorDump("mad2");
  pmd1.AddOwnershipEdge(MemoryAllocatorDumpGuid(42),
                        MemoryAllocatorDumpGuid(4242));

  RawProcessMemoryDump pmd2(std::move(pmd1));

  EXPECT_EQ(1u, pmd2.allocator_dumps().count("mad1"));
  EXPECT_EQ(1u, pmd2.allocator_dumps().count("mad2"));
  EXPECT_EQ(LevelOfDetail::DETAILED, pmd2.dump_args());
  EXPECT_EQ(1u, pmd2.allocator_dumps_edges().size());
}

TEST(RawProcessMemoryDumpTest, MoveAssignment) {
  RawProcessMemoryDump pmd1 = RawProcessMemoryDump(kLevelOfDetail);
  pmd1.CreateAllocatorDump("mad1");
  pmd1.CreateAllocatorDump("mad2");
  pmd1.AddOwnershipEdge(MemoryAllocatorDumpGuid(42),
                        MemoryAllocatorDumpGuid(4242));

  RawProcessMemoryDump pmd2(LevelOfDetail::BACKGROUND);
  pmd2.CreateAllocatorDump("malloc");

  pmd2 = std::move(pmd1);
  EXPECT_EQ(1u, pmd2.allocator_dumps().count("mad1"));
  EXPECT_EQ(1u, pmd2.allocator_dumps().count("mad2"));
  EXPECT_EQ(0u, pmd2.allocator_dumps().count("mad3"));
  EXPECT_EQ(LevelOfDetail::DETAILED, pmd2.dump_args());
  EXPECT_EQ(1u, pmd2.allocator_dumps_edges().size());
}

TEST(RawProcessMemoryDumpTest, Clear) {
  std::unique_ptr<RawProcessMemoryDump> pmd1(
      new RawProcessMemoryDump(kLevelOfDetail));
  pmd1->CreateAllocatorDump("mad1");
  pmd1->CreateAllocatorDump("mad2");
  ASSERT_FALSE(pmd1->allocator_dumps().empty());

  pmd1->AddOwnershipEdge(MemoryAllocatorDumpGuid(42),
                         MemoryAllocatorDumpGuid(4242));

  MemoryAllocatorDumpGuid shared_mad_guid1(1);
  MemoryAllocatorDumpGuid shared_mad_guid2(2);
  pmd1->CreateSharedGlobalAllocatorDump(shared_mad_guid1);
  pmd1->CreateSharedGlobalAllocatorDump(shared_mad_guid2);

  pmd1->Clear();
  ASSERT_TRUE(pmd1->allocator_dumps().empty());
  ASSERT_TRUE(pmd1->allocator_dumps_edges().empty());
  ASSERT_EQ(nullptr, pmd1->GetAllocatorDump("mad1"));
  ASSERT_EQ(nullptr, pmd1->GetAllocatorDump("mad2"));
  ASSERT_EQ(nullptr, pmd1->GetSharedGlobalAllocatorDump(shared_mad_guid1));
  ASSERT_EQ(nullptr, pmd1->GetSharedGlobalAllocatorDump(shared_mad_guid2));

  // Check that the pmd can be reused and behaves as expected.
  auto* mad1 = pmd1->CreateAllocatorDump("mad1");
  auto* mad3 = pmd1->CreateAllocatorDump("mad3");
  auto* shared_mad1 = pmd1->CreateSharedGlobalAllocatorDump(shared_mad_guid1);
  auto* shared_mad2 =
      pmd1->CreateWeakSharedGlobalAllocatorDump(shared_mad_guid2);
  ASSERT_EQ(4u, pmd1->allocator_dumps().size());
  ASSERT_EQ(mad1, pmd1->GetAllocatorDump("mad1"));
  ASSERT_EQ(nullptr, pmd1->GetAllocatorDump("mad2"));
  ASSERT_EQ(mad3, pmd1->GetAllocatorDump("mad3"));
  ASSERT_EQ(shared_mad1, pmd1->GetSharedGlobalAllocatorDump(shared_mad_guid1));
  ASSERT_EQ(false, shared_mad1->is_weak());
  ASSERT_EQ(shared_mad2, pmd1->GetSharedGlobalAllocatorDump(shared_mad_guid2));
  ASSERT_EQ(true, shared_mad2->is_weak());

  pmd1.reset();
}

TEST(RawProcessMemoryDumpTest, OverrideOwnershipEdge) {
  std::unique_ptr<RawProcessMemoryDump> pmd(
      new RawProcessMemoryDump(kLevelOfDetail));

  auto* shm_dump1 = pmd->CreateAllocatorDump("shared_mem/seg1");
  auto* shm_dump2 = pmd->CreateAllocatorDump("shared_mem/seg2");
  auto* shm_dump3 = pmd->CreateAllocatorDump("shared_mem/seg3");
  auto* shm_dump4 = pmd->CreateAllocatorDump("shared_mem/seg4");

  // Create one allocation with an auto-assigned guid and mark it as a
  // suballocation of "fakealloc/allocated_objects".
  auto* child1_dump = pmd->CreateAllocatorDump("shared_mem/child/seg1");
  pmd->AddOverridableOwnershipEdge(child1_dump->guid(), shm_dump1->guid(),
                                   0 /* importance */);
  auto* child2_dump = pmd->CreateAllocatorDump("shared_mem/child/seg2");
  pmd->AddOwnershipEdge(child2_dump->guid(), shm_dump2->guid(),
                        3 /* importance */);
  MemoryAllocatorDumpGuid shared_mad_guid(1);
  pmd->CreateSharedGlobalAllocatorDump(shared_mad_guid);
  pmd->AddOverridableOwnershipEdge(shm_dump3->guid(), shared_mad_guid,
                                   0 /* importance */);
  auto* child4_dump = pmd->CreateAllocatorDump("shared_mem/child/seg4");
  pmd->AddOverridableOwnershipEdge(child4_dump->guid(), shm_dump4->guid(),
                                   4 /* importance */);

  const RawProcessMemoryDump::AllocatorDumpEdgesMap& edges =
      pmd->allocator_dumps_edges();
  EXPECT_EQ(4u, edges.size());
  EXPECT_EQ(shm_dump1->guid(), edges.find(child1_dump->guid())->second->target);
  EXPECT_EQ(0, edges.find(child1_dump->guid())->second->importance);
  EXPECT_TRUE(edges.find(child1_dump->guid())->second->overridable);
  EXPECT_EQ(shm_dump2->guid(), edges.find(child2_dump->guid())->second->target);
  EXPECT_EQ(3, edges.find(child2_dump->guid())->second->importance);
  EXPECT_FALSE(edges.find(child2_dump->guid())->second->overridable);
  EXPECT_EQ(shared_mad_guid, edges.find(shm_dump3->guid())->second->target);
  EXPECT_EQ(0, edges.find(shm_dump3->guid())->second->importance);
  EXPECT_TRUE(edges.find(shm_dump3->guid())->second->overridable);
  EXPECT_EQ(shm_dump4->guid(), edges.find(child4_dump->guid())->second->target);
  EXPECT_EQ(4, edges.find(child4_dump->guid())->second->importance);
  EXPECT_TRUE(edges.find(child4_dump->guid())->second->overridable);

  // These should override old edges:
  pmd->AddOwnershipEdge(child1_dump->guid(), shm_dump1->guid(),
                        1 /* importance */);
  pmd->AddOwnershipEdge(shm_dump3->guid(), shared_mad_guid, 2 /* importance */);
  // This should not change the old edges.
  pmd->AddOverridableOwnershipEdge(child2_dump->guid(), shm_dump2->guid(),
                                   0 /* importance */);
  pmd->AddOwnershipEdge(child4_dump->guid(), shm_dump4->guid(),
                        0 /* importance */);

  EXPECT_EQ(4u, edges.size());
  EXPECT_EQ(shm_dump1->guid(), edges.find(child1_dump->guid())->second->target);
  EXPECT_EQ(1, edges.find(child1_dump->guid())->second->importance);
  EXPECT_FALSE(edges.find(child1_dump->guid())->second->overridable);
  EXPECT_EQ(shm_dump2->guid(), edges.find(child2_dump->guid())->second->target);
  EXPECT_EQ(3, edges.find(child2_dump->guid())->second->importance);
  EXPECT_FALSE(edges.find(child2_dump->guid())->second->overridable);
  EXPECT_EQ(shared_mad_guid, edges.find(shm_dump3->guid())->second->target);
  EXPECT_EQ(2, edges.find(shm_dump3->guid())->second->importance);
  EXPECT_FALSE(edges.find(shm_dump3->guid())->second->overridable);
  EXPECT_EQ(shm_dump4->guid(), edges.find(child4_dump->guid())->second->target);
  EXPECT_EQ(4, edges.find(child4_dump->guid())->second->importance);
  EXPECT_FALSE(edges.find(child4_dump->guid())->second->overridable);
}

TEST(RawProcessMemoryDumpTest, Suballocations) {
  std::unique_ptr<RawProcessMemoryDump> pmd(
      new RawProcessMemoryDump(kLevelOfDetail));
  const std::string allocator_dump_name = "fakealloc/allocated_objects";
  pmd->CreateAllocatorDump(allocator_dump_name);

  // Create one allocation with an auto-assigned guid and mark it as a
  // suballocation of "fakealloc/allocated_objects".
  auto* pic1_dump = pmd->CreateAllocatorDump("picturemanager/picture1");
  pmd->AddSuballocation(pic1_dump->guid(), allocator_dump_name);

  // Same here, but this time create an allocation with an explicit guid.
  auto* pic2_dump = pmd->CreateAllocatorDump("picturemanager/picture2",
                                             MemoryAllocatorDumpGuid(0x42));
  pmd->AddSuballocation(pic2_dump->guid(), allocator_dump_name);

  // Now check that AddSuballocation() has created anonymous child dumps under
  // "fakealloc/allocated_objects".
  auto anon_node_1_it = pmd->allocator_dumps().find(
      allocator_dump_name + "/__" + pic1_dump->guid().ToString());
  ASSERT_NE(pmd->allocator_dumps().end(), anon_node_1_it);

  auto anon_node_2_it =
      pmd->allocator_dumps().find(allocator_dump_name + "/__42");
  ASSERT_NE(pmd->allocator_dumps().end(), anon_node_2_it);

  // Finally check that AddSuballocation() has created also the
  // edges between the pictures and the anonymous allocator child dumps.
  bool found_edge[2]{false, false};
  for (const auto& e : pmd->allocator_dumps_edges()) {
    found_edge[0] |= (e.first == pic1_dump->guid() &&
                      e.second->target == anon_node_1_it->second->guid());
    found_edge[1] |= (e.first == pic2_dump->guid() &&
                      e.second->target == anon_node_2_it->second->guid());
  }
  ASSERT_TRUE(found_edge[0]);
  ASSERT_TRUE(found_edge[1]);

  pmd.reset();
}

TEST(RawProcessMemoryDumpTest, GlobalAllocatorDumpTest) {
  std::unique_ptr<RawProcessMemoryDump> pmd(
      new RawProcessMemoryDump(kLevelOfDetail));
  MemoryAllocatorDumpGuid shared_mad_guid(1);
  auto* shared_mad1 = pmd->CreateWeakSharedGlobalAllocatorDump(shared_mad_guid);
  ASSERT_EQ(shared_mad_guid, shared_mad1->guid());
  ASSERT_EQ(true, shared_mad1->is_weak());

  auto* shared_mad2 = pmd->GetSharedGlobalAllocatorDump(shared_mad_guid);
  ASSERT_EQ(shared_mad1, shared_mad2);
  ASSERT_EQ(true, shared_mad1->is_weak());

  auto* shared_mad3 = pmd->CreateWeakSharedGlobalAllocatorDump(shared_mad_guid);
  ASSERT_EQ(shared_mad1, shared_mad3);
  ASSERT_EQ(true, shared_mad1->is_weak());

  auto* shared_mad4 = pmd->CreateSharedGlobalAllocatorDump(shared_mad_guid);
  ASSERT_EQ(shared_mad1, shared_mad4);
  ASSERT_EQ(false, shared_mad1->is_weak());

  auto* shared_mad5 = pmd->CreateWeakSharedGlobalAllocatorDump(shared_mad_guid);
  ASSERT_EQ(shared_mad1, shared_mad5);
  ASSERT_EQ(false, shared_mad1->is_weak());
}

}  // namespace trace_processor
}  // namespace perfetto
