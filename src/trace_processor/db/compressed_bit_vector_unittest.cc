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

#include "src/trace_processor/db/compressed_bit_vector.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

TEST(CompressedBitVectorUnittest, CompressSmoke) {
  CompressedBitVector bv(5, 10, 10);
  ASSERT_EQ(bv.size(), 10u);
  ASSERT_EQ(bv.GetNumBitsSet(), 5u);
  ASSERT_EQ(bv.IndexOfNthSet(0), 5u);
  ASSERT_EQ(bv.IndexOfNthSet(4), 9u);

  bv.Append(true);
  ASSERT_EQ(bv.size(), 11u);
  ASSERT_EQ(bv.GetNumBitsSet(), 6u);
  ASSERT_EQ(bv.IndexOfNthSet(5), 10u);
}

TEST(CompressedBitVectorUnittest, Set) {
  CompressedBitVector bv(3, true);
  bv.Set(0, false);
  bv.Set(1, true);

  ASSERT_EQ(bv.size(), 3u);
  ASSERT_FALSE(bv.IsSet(0));
  ASSERT_TRUE(bv.IsSet(1));
  ASSERT_TRUE(bv.IsSet(2));
}

TEST(CompressedBitVectorUnittest, Append) {
  CompressedBitVector bv;
  bv.Append(true);
  bv.Append(false);

  ASSERT_EQ(bv.size(), 2u);
  ASSERT_TRUE(bv.IsSet(0));
  ASSERT_FALSE(bv.IsSet(1));
}

TEST(CompressedBitVectorUnittest, GetNumBitsSet) {
  CompressedBitVector bv(6, false);
  bv.Set(1, true);
  bv.Set(2, true);
  bv.Set(4, true);

  ASSERT_EQ(bv.GetNumBitsSet(), 3u);

  ASSERT_EQ(bv.GetNumBitsSet(0), 0u);
  ASSERT_EQ(bv.GetNumBitsSet(1), 0u);
  ASSERT_EQ(bv.GetNumBitsSet(2), 1u);
  ASSERT_EQ(bv.GetNumBitsSet(3), 2u);
  ASSERT_EQ(bv.GetNumBitsSet(4), 2u);
  ASSERT_EQ(bv.GetNumBitsSet(5), 3u);
  ASSERT_EQ(bv.GetNumBitsSet(6), 3u);
}

TEST(CompressedBitVectorUnittest, IndexOfNthSet) {
  CompressedBitVector bv(6, false);
  bv.Set(1, true);
  bv.Set(2, true);
  bv.Set(4, true);

  ASSERT_EQ(bv.IndexOfNthSet(0), 1u);
  ASSERT_EQ(bv.IndexOfNthSet(1), 2u);
  ASSERT_EQ(bv.IndexOfNthSet(2), 4u);
}

TEST(CompressedBitVectorUnittest, Resize) {
  CompressedBitVector bv(1, false);
  bv.Resize(2, true);
  bv.Resize(3, false);

  ASSERT_EQ(bv.IsSet(1), true);
  ASSERT_EQ(bv.IsSet(2), false);

  bv.Resize(2, false);

  ASSERT_EQ(bv.size(), 2u);
  ASSERT_EQ(bv.IsSet(1), true);
}

TEST(CompressedBitVectorUnittest, UpdateSetBits) {
  CompressedBitVector bv(6, false);
  bv.Set(1, true);
  bv.Set(2, true);
  bv.Set(4, true);

  ASSERT_EQ(bv.GetNumBitsSet(), 3u);

  CompressedBitVector picker(3u, true);
  picker.Set(1, false);

  ASSERT_EQ(picker.GetNumBitsSet(), 2u);

  auto res = bv.UpdateSetBits(picker);
  ASSERT_EQ(res.GetNumBitsSet(), 2u);

  ASSERT_TRUE(res.IsSet(1));
  ASSERT_FALSE(res.IsSet(2));
  ASSERT_TRUE(res.IsSet(4));
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
