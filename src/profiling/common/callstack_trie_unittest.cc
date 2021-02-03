/*
 * Copyright (C) 2021 The Android Open Source Project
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

#include "src/profiling/common/callstack_trie.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace profiling {
namespace {

TEST(GlobalCallstackTrieTest, InternSame) {
  GlobalCallstackTrie trie;
  unwindstack::FrameData loc{};
  loc.function_name = "my_little_function";
  loc.function_offset = 123;
  loc.map_name = "functions.so";
  loc.map_elf_start_offset = 100;
  loc.map_exact_offset = 110;
  loc.map_start = 0x3000;
  loc.map_end = 0x2500;
  loc.map_load_bias = 1024;
  EXPECT_EQ(trie.InternCodeLocation(loc, "123").id(),
            trie.InternCodeLocation(loc, "123").id());
}

TEST(GlobalCallstackTrieTest, InternDifferent) {
  GlobalCallstackTrie trie;
  unwindstack::FrameData loc{};
  loc.function_name = "my_little_function";
  loc.function_offset = 123;
  loc.map_name = "functions.so";
  loc.map_elf_start_offset = 100;
  loc.map_exact_offset = 110;
  loc.map_start = 0x3000;
  loc.map_end = 0x3500;
  loc.map_load_bias = 1024;
  unwindstack::FrameData loc2 = loc;
  loc2.function_name = "other_function";
  EXPECT_NE(trie.InternCodeLocation(loc, "123").id(),
            trie.InternCodeLocation(loc2, "123").id());
}

TEST(GlobalCallstackTrieTest, InternDiffersInMapInstance) {
  GlobalCallstackTrie trie;
  unwindstack::FrameData loc{};
  loc.function_name = "my_little_function";
  loc.function_offset = 123;
  loc.map_name = "functions.so";
  loc.map_elf_start_offset = 100;
  loc.map_exact_offset = 110;
  loc.map_start = 0x3000;
  loc.map_end = 0x3500;
  loc.map_load_bias = 1024;
  unwindstack::FrameData loc2 = loc;
  loc2.map_start = 0x1000;
  loc2.map_end = 0x1500;
  EXPECT_EQ(trie.InternCodeLocation(loc, "123").id(),
            trie.InternCodeLocation(loc2, "123").id());
}

}  // namespace
}  // namespace profiling
}  // namespace perfetto
