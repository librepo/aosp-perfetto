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

#include "src/profiling/memory/flat_hash_table.h"

#include <thread>

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace profiling {
namespace {

TEST(FlatHashTableTest, Simple) {
  std::atomic<uint64_t> raw_table[1024];
  FlatHashTable table(0, 1, &raw_table[0], 1024);
  table.Reset();
  EXPECT_FALSE(table.ContainsForTesting(2));
  table.Add(2);
  EXPECT_TRUE(table.ContainsForTesting(2));
  table.Delete(2);
  EXPECT_FALSE(table.ContainsForTesting(2));
}

TEST(FlatHashTableTest, Degenerate) {
  std::atomic<uint64_t> raw_table[1024];
  FlatHashTable table(0, 1, &raw_table[0], 1024);
  table.Reset();
  for (uint64_t i = 2; i < 2048; ++i) {
    table.Add(i);
  }
  EXPECT_TRUE(table.ContainsForTesting(2049));
}

TEST(FlatHashTableTest, ReInsert) {
  std::atomic<uint64_t> raw_table[1024];
  FlatHashTable table(0, 1, &raw_table[0], 1024);
  table.Reset();
  EXPECT_FALSE(table.ContainsForTesting(2));
  table.Add(2);
  EXPECT_TRUE(table.ContainsForTesting(2));
  table.Delete(2);
  EXPECT_FALSE(table.ContainsForTesting(2));
  table.Add(2);
  EXPECT_TRUE(table.ContainsForTesting(2));
}

TEST(FlatHashTableTest, Poison) {
  FlatHashTable table;
  table.Poison();
  table.Reset();
  EXPECT_TRUE(table.ContainsForTesting(2));
  table.Add(3);
}

TEST(FlatHashTableTest, DegenerateReset) {
  std::atomic<uint64_t> raw_table[1024];
  FlatHashTable table(0, 1, &raw_table[0], 1024);
  table.Reset();
  for (uint64_t i = 2; i < 2048; ++i) {
    table.Add(i);
  }
  EXPECT_TRUE(table.ContainsForTesting(2049));
  table.Reset();
  EXPECT_FALSE(table.ContainsForTesting(2));
  table.Add(2);
  EXPECT_TRUE(table.ContainsForTesting(2));
}

}  // namespace
}  // namespace profiling
}  // namespace perfetto
