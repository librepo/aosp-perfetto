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

#include "src/trace_processor/bit_vector.h"

#include <gtest/gtest.h>

namespace perfetto {
namespace trace_processor {
namespace {

TEST(BitVectorUnittest, Smoke) {
  BitVector bv(3u, false);
  ASSERT_EQ(bv.Size(), 3u);
  ASSERT_EQ(bv.SetBitsCount(), 0u);
  ASSERT_FALSE(bv.IsSet(0u));
  ASSERT_FALSE(bv.IsSet(1u));
  ASSERT_FALSE(bv.IsSet(2u));
  ASSERT_EQ(bv.NextSet(0u), 3u);

  auto is_set = bv.BatchIsSet(BitVector(3u, true));
  ASSERT_FALSE(is_set.IsSet(0u));
  ASSERT_FALSE(is_set.IsSet(1u));
  ASSERT_FALSE(is_set.IsSet(2u));

  // Set the middle bit to true.
  bv.Set(1, true);

  ASSERT_EQ(bv.SetBitsCount(), 1u);
  ASSERT_TRUE(bv.IsSet(1u));
  ASSERT_EQ(bv.NextSet(0u), 1u);

  is_set = bv.BatchIsSet(BitVector(3u, true));
  ASSERT_TRUE(is_set.IsSet(1u));

  // Set the middle bit back to false.
  bv.UpdateSetBits(BitVector(1u, false));

  ASSERT_EQ(bv.SetBitsCount(), 0u);
  ASSERT_FALSE(bv.IsSet(1u));

  bv.Append(true);
  ASSERT_EQ(bv.SetBitsCount(), 1u);
  ASSERT_TRUE(bv.IsSet(3u));
}

TEST(BitVectorUnittest, UpdateSetBits) {
  BitVector bv(4u, true);

  // Create a bv with alternating true, false pattern.
  BitVector fst(4u, false);
  fst.Set(0u, true);
  fst.Set(2u, true);

  bv.UpdateSetBits(fst);

  ASSERT_EQ(bv.SetBitsCount(), 2u);
  ASSERT_TRUE(bv.IsSet(0u));
  ASSERT_FALSE(bv.IsSet(1u));
  ASSERT_TRUE(bv.IsSet(2u));
  ASSERT_FALSE(bv.IsSet(3u));

  // Only set the third bit.
  BitVector sec(2u, true);
  sec.Set(0u, false);

  bv.UpdateSetBits(sec);

  ASSERT_EQ(bv.SetBitsCount(), 1u);
  ASSERT_FALSE(bv.IsSet(0u));
  ASSERT_TRUE(bv.IsSet(2u));
}

TEST(BitVectorUnittest, BatchIsSet) {
  BitVector bv(4u, true);

  // Create a bv with alternating true, false pattern.
  BitVector fst(4u, false);
  fst.Set(0u, true);
  fst.Set(2u, true);

  auto res = bv.BatchIsSet(fst);
  ASSERT_TRUE(res.IsSet(0u));
  ASSERT_TRUE(res.IsSet(1u));
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
