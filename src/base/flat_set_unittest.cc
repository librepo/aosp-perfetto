/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include "perfetto/ext/base/flat_set.h"

#include <random>
#include <set>

#include "test/gtest_and_gmock.h"

using testing::ElementsAreArray;
using testing::UnorderedElementsAre;

namespace perfetto {
namespace base {
namespace {

TEST(IntSetTest, InsertAndLookup) {
  FlatSet<long> iset;
  for (int i = 0; i < 3; i++) {
    EXPECT_TRUE(iset.empty());
    EXPECT_EQ(iset.size(), 0u);
    EXPECT_EQ(iset.begin(), iset.end());
    EXPECT_FALSE(iset.count(1));

    iset.insert(1);
    iset.insert(1);
    EXPECT_FALSE(iset.empty());
    EXPECT_EQ(iset.size(), 1u);
    EXPECT_NE(iset.begin(), iset.end());
    EXPECT_TRUE(iset.count(1));
    EXPECT_FALSE(iset.count(0));
    EXPECT_FALSE(iset.count(-1));

    iset.insert(7);
    iset.insert(-4);
    iset.insert(11);
    iset.insert(-13);
    EXPECT_EQ(iset.size(), 5u);
    EXPECT_TRUE(iset.count(1));
    EXPECT_TRUE(iset.count(7));
    EXPECT_TRUE(iset.count(-4));
    EXPECT_TRUE(iset.count(11));
    EXPECT_TRUE(iset.count(-13));

    EXPECT_THAT(iset, UnorderedElementsAre(-13, -4, 1, 7, 11));
    iset.clear();
  }
}

TEST(IntSetTest, GoldenTest) {
  FlatSet<int> iset;
  std::set<int> gold_set;
  static std::minstd_rand rng(0);
  for (int i = 0; i < 1000; i++) {
    const int val = static_cast<int>(rng());
    iset.insert(val);
    gold_set.insert(val);
  }

  // The sorting here is just to make the test faster (20s -> 180ms), the
  // UnorderedElementsAre comparison seems super slow.
  EXPECT_EQ(iset.size(), gold_set.size());
  std::set<int> sorted_iset(iset.begin(), iset.end());
  EXPECT_THAT(sorted_iset, ElementsAreArray(gold_set));
}

}  // namespace
}  // namespace base
}  // namespace perfetto
