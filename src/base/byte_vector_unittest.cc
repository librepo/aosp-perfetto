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

#include "perfetto/ext/base/byte_vector.h"

#include <random>

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace base {
namespace {

void FillTest(ByteVector* v) {
  std::minstd_rand0 rnd_engine(0);

  uint8_t val = static_cast<uint8_t>(rnd_engine());
  size_t old_size = v->size();
  v->push_back(val);
  ASSERT_EQ(v->size(), old_size + 1);
  ASSERT_EQ((*v)[old_size], val);

  for (int i = 0; i < 100; i++) {
    val = static_cast<uint8_t>(rnd_engine());
    size_t new_size = rnd_engine() % (1024 * 1024);
    v->resize(new_size);
    memset(v->data(), val, new_size);
    ASSERT_EQ((*v)[0], val);
    ASSERT_EQ((*v)[new_size - 1], val);
    ASSERT_EQ(std::distance(v->begin(), v->end()), static_cast<int>(v->size()));
  }
}

TEST(ByteVectorTest, UseAndMoveOperators) {
  ByteVector v;
  ASSERT_EQ(v.size(), 0u);

  v.push_back(42u);
  ASSERT_EQ(v.size(), 1u);
  ASSERT_EQ(v[0], 42u);

  v.resize(0);
  ASSERT_EQ(v.size(), 0u);

  v.push_back(43u);
  ASSERT_EQ(v.size(), 1u);
  ASSERT_EQ(v[0], 43u);

  FillTest(&v);

  v.resize(4);
  memcpy(v.data(), "0123", 4);
  for (uint8_t c : v)
    ASSERT_EQ(v[c - '0'], c);
}

TEST(ByteVectorTest, CopyAndMoveOperators) {
  ByteVector v;
  v.resize(4);
  memcpy(v.data(), "abcd", 4);

  // Copy ctor.
  {
    ByteVector v2(v);
    ASSERT_EQ(v2.size(), 4u);
    ASSERT_NE(v.data(), v2.data());  // Pointers must differ.
    ASSERT_EQ(memcmp(v.data(), v2.data(), v2.size()), 0);
    FillTest(&v2);
  }

  // Copy assignment.
  {
    ByteVector v2;
    v2.resize(0);
    v2 = v;
    ASSERT_EQ(v2.size(), 4u);
    ASSERT_NE(v.data(), v2.data());  // Pointers must differ.
    ASSERT_EQ(memcmp(v.data(), v2.data(), v2.size()), 0);
    FillTest(&v2);
  }

  // Move ctor.
  {
    uint8_t* data = v.data();
    ByteVector v2(std::move(v));
    ASSERT_EQ(v2.data(), data);
    ASSERT_EQ(v2.size(), 4u);
    ASSERT_EQ(memcmp(v2.data(), "abcd", 4), 0);
    FillTest(&v2);

    // Old vector should still be usable.
    ASSERT_EQ(v.size(), 0u);
    FillTest(&v);
    v.resize(0);
  }

  // Move assignment.
  {
    uint8_t* data = v.data();
    ByteVector v2(std::move(v));
    ASSERT_EQ(v2.data(), data);
    ASSERT_EQ(v2.size(), 0u);
    FillTest(&v2);

    // Old vector should still be usable.
    ASSERT_EQ(v.size(), 0u);
    FillTest(&v);
  }
}

}  // namespace
}  // namespace base
}  // namespace perfetto
