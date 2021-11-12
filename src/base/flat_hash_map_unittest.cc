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

#include "perfetto/ext/base/flat_hash_map.h"

#include <random>
#include <unordered_map>

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace base {
namespace {

TEST(FlatHashMapTest, VsUnorderedMap) {
  std::unordered_map<int, int> umap;
  FlatHashMap<int, int> fmap;

  std::minstd_rand0 rng(0);
  for (int i = 0; i < 10000; i++) {
    int key = static_cast<int>(rng());
    int value = i;

    bool inserted_u = umap.insert({key, value}).second;
    bool inserted_f = fmap.Insert(key, value);
    EXPECT_EQ(inserted_u, inserted_f);
    int* res = fmap.Lookup(key);
    ASSERT_NE(res, nullptr);
    EXPECT_EQ(*res, value);
  }

  size_t iter = 0;
  for (const auto& kv : umap) {
    int key = kv.first;
    int* res = fmap.Lookup(key);
    iter++;
    ASSERT_NE(res, nullptr) << iter;
    EXPECT_EQ(*res, kv.second) << iter;
  }

  for (int i = 0; i < 10000; i++) {
    int key = static_cast<int>(rng());
    auto it = umap.find(key);
    auto* res = fmap.Lookup(key);
    ASSERT_EQ(it == umap.end(), res == nullptr);
    if (res)
      EXPECT_EQ(*res, it->second);
  }
}

TEST(FlatHashMapTest, Test) {
  std::minstd_rand0 rng(0);
  // static constexpr int kDistinctValues = 100000000;
  perfetto::base::FlatHashMap<int, int> fmap;
  for (int i = 0; i < 10000; i++) {
    int n = static_cast<int>(rng());  // % kDistinctValues;
    fmap.Insert(n, n);
  }
  // auto print_hist = [] (const std::vector<size_t>& values) {
  //   constexpr size_t kRatio = 4;
  //   std::vector<int> hist;
  //   int entries = 0;
  //   for (auto v : values) {
  //     size_t bucket = (v + kRatio - 1) / kRatio;
  //     if (bucket >= hist.size())
  //       hist.resize(bucket + 1);
  //     hist[bucket]++;
  //     entries++;
  //   }
  //   for (size_t bucket = 0; bucket < hist.size(); bucket++) {
  //     PERFETTO_LOG("[%3zu, %3zu]\t\t= %2.2f %% \t\t %d", bucket * kRatio,
  //     (bucket + 1) * kRatio, hist[bucket] * 100.0 / entries, hist[bucket]);
  //   }

  // };
  // PERFETTO_LOG("success probing");
  // print_hist(fmap.probes);
  // PERFETTO_LOG("failed probing");
  // print_hist(fmap.probes_fail);
  // PERFETTO_LOG("probes: %zu %zu = %zu", fmap.probes.size(),
  // fmap.probes_fail.size(), fmap.probes.size() + fmap.probes_fail.size());
}

}  // namespace
}  // namespace base
}  // namespace perfetto
