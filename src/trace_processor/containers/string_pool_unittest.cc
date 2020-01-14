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

#include "src/trace_processor/containers/string_pool.h"

#include <random>

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

class StringPoolTest : public testing::TestWithParam<size_t /*block_size*/> {
 protected:
  StringPoolTest() : pool_(GetParam()) {}

  StringPool pool_;
};

TEST_P(StringPoolTest, EmptyPool) {
  ASSERT_EQ(pool_.Get(0).c_str(), nullptr);

  auto it = pool_.CreateIterator();
  ASSERT_TRUE(it);
  ASSERT_EQ(it.StringView().c_str(), nullptr);
  ASSERT_FALSE(++it);
}

TEST_P(StringPoolTest, InternAndRetrieve) {
  static char kString[] = "Test String";
  auto id = pool_.InternString(kString);
  ASSERT_STREQ(pool_.Get(id).c_str(), kString);
  ASSERT_EQ(pool_.Get(id), kString);
  ASSERT_EQ(id, pool_.InternString(kString));
}

TEST_P(StringPoolTest, NullPointerHandling) {
  auto id = pool_.InternString(NullTermStringView());
  ASSERT_EQ(id, 0u);
  ASSERT_EQ(pool_.Get(id).c_str(), nullptr);
}

TEST_P(StringPoolTest, Iterator) {
  auto it = pool_.CreateIterator();
  ASSERT_TRUE(it);
  ASSERT_EQ(it.StringView().c_str(), nullptr);
  ASSERT_FALSE(++it);

  static char kString[] = "Test String";
  pool_.InternString(kString);

  it = pool_.CreateIterator();
  ASSERT_TRUE(++it);
  ASSERT_STREQ(it.StringView().c_str(), kString);
  ASSERT_FALSE(++it);
}

TEST_P(StringPoolTest, ConstIterator) {
  static char kString[] = "Test String";
  pool_.InternString(kString);

  const StringPool& const_pool = pool_;

  auto it = const_pool.CreateIterator();
  ASSERT_TRUE(it);
  ASSERT_TRUE(++it);
  ASSERT_STREQ(it.StringView().c_str(), kString);
  ASSERT_FALSE(++it);
}

TEST_P(StringPoolTest, StressTest) {
  // First create a buffer with 8MB of random characters.
  constexpr size_t kBufferSize = 8 * 1024 * 1024;
  std::minstd_rand0 rnd_engine(0);
  std::unique_ptr<char[]> buffer(new char[kBufferSize]);
  for (size_t i = 0; i < kBufferSize; i++)
    buffer.get()[i] = 'A' + (rnd_engine() % 26);

  // Next create strings of length 0 to 16k in length from this buffer and
  // intern them, storing their ids.
  std::multimap<StringPool::Id, base::StringView> string_map;
  constexpr uint16_t kMaxStrSize = 16u * 1024u - 1;
  for (size_t i = 0;;) {
    size_t length = static_cast<uint64_t>(rnd_engine()) % (kMaxStrSize + 1);
    if (i + length > kBufferSize)
      break;

    auto str = base::StringView(&buffer.get()[i], length);
    string_map.emplace(pool_.InternString(str), str);
    i += length;
  }

  // Finally, iterate through each string in the string pool, check that all ids
  // that match in the multimap are equal, and finish by checking we've removed
  // every item in the multimap.
  for (auto it = pool_.CreateIterator(); it; ++it) {
    ASSERT_EQ(it.StringView(), pool_.Get(it.StringId()));

    auto it_pair = string_map.equal_range(it.StringId());
    for (auto in_it = it_pair.first; in_it != it_pair.second; ++in_it) {
      ASSERT_EQ(it.StringView(), in_it->second);
    }
    string_map.erase(it_pair.first, it_pair.second);
  }
  ASSERT_EQ(string_map.size(), 0u);
}

TEST_P(StringPoolTest, BigString) {
  constexpr size_t kBigStringSize = 33 * 1024 * 1024;
  std::unique_ptr<char[]> str1(new char[kBigStringSize + 1]);
  std::unique_ptr<char[]> str2(new char[kBigStringSize + 1]);
  for (size_t i = 0; i < kBigStringSize; i++) {
    str1.get()[i] = 'A' + static_cast<char>(i % 32);
    str2.get()[i] = 'A' + static_cast<char>((i + 7) % 32);
  }
  str1.get()[kBigStringSize] = '\0';
  str2.get()[kBigStringSize] = '\0';

  StringPool::Id id1 =
      pool_.InternString(base::StringView(str1.get(), kBigStringSize));
  StringPool::Id id2 =
      pool_.InternString(base::StringView(str2.get(), kBigStringSize));

  ASSERT_EQ(str1.get(), pool_.Get(id1));
  ASSERT_EQ(str2.get(), pool_.Get(id2));
}

INSTANTIATE_TEST_SUITE_P(BlockSize,
                         StringPoolTest,
                         testing::Values(kDefaultBlockSize, 1024 * 1024));

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
