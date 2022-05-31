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
#include "src/trace_processor/trace_sorter_queue.h"
#include "gtest/gtest.h"
#include "src/trace_processor/types/variadic.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace trace_sorter_internal {

#if PERFETTO_DCHECK_IS_ON()
constexpr uint32_t DCHECK_SIZE_BLOCK = 8ul;
#else
constexpr uint32_t DCHECK_SIZE_BLOCK = 0ul;
#endif

using ::testing::_;

TEST(VariadicQueueUnittest, Initialized) {
  VariadicQueue queue;
  ASSERT_EQ(queue.CurrentMemBlockOffset(), 0ul);
  EXPECT_TRUE(queue.empty());
}

TEST(VariadicQueueUnittest, CurrentMemBlockOffset) {
  VariadicQueue queue;
  ASSERT_EQ(queue.CurrentMemBlockOffset(), 0ul);
  queue.AppendMemBlock<int64_t>(1);
  ASSERT_EQ(queue.CurrentMemBlockOffset(), 8ul + DCHECK_SIZE_BLOCK);
  std::vector<int64_t> numbers(2);
  queue.AppendMemBlock<std::vector<int64_t>>(std::move(numbers));
  ASSERT_EQ(queue.CurrentMemBlockOffset(),
            8ul + 2 * 8ul + 8ul + 2ul * DCHECK_SIZE_BLOCK);
}

TEST(VariadicQueueUnittest, AddAndEvict) {
  VariadicQueue queue;
  queue.AppendMemBlock<int64_t>(10);
  ASSERT_EQ(queue.CurrentMemBlockOffset(), 8ul + DCHECK_SIZE_BLOCK);
  ASSERT_EQ(
      queue.GlobalMemOffsetFromLastBlockOffset(queue.CurrentMemBlockOffset()),
      queue.CurrentMemBlockOffset());
  queue.EvictMemBlock<int64_t>(0);
  EXPECT_TRUE(queue.empty());
}

TEST(VariadicQueueUnittest, StartNewBlock) {
  auto queue = VariadicQueue::VariadicQueueForTesting(8 + DCHECK_SIZE_BLOCK);
  queue.AppendMemBlock<char>('z');
  ASSERT_EQ(queue.CurrentMemBlockOffset(), 8ul + DCHECK_SIZE_BLOCK);
  queue.AppendMemBlock<int64_t>(10);
#if PERFETTO_DCHECK_IS_ON()
  ASSERT_EQ(queue.CurrentMemBlockOffset(), 32ul);
#else
  ASSERT_EQ(queue.CurrentMemBlockOffset(), 16ul);
#endif
}

TEST(VariadicQueueUnittest, RemoveEmptyFront) {
  auto queue = VariadicQueue::VariadicQueueForTesting(8 + DCHECK_SIZE_BLOCK);
  auto off1 = queue.AppendMemBlock<int64_t>(10);
  auto off2 = queue.AppendMemBlock<int64_t>(10);
  ASSERT_EQ(queue.GlobalMemOffsetFromLastBlockOffset(8),
            16ul + DCHECK_SIZE_BLOCK);
  queue.EvictMemBlock<int64_t>(off1);
  queue.EvictMemBlock<int64_t>(off2);
  EXPECT_FALSE(queue.empty());
  queue.RemoveEmptyFront();
  EXPECT_TRUE(queue.empty());
}

}  // namespace trace_sorter_internal
}  // namespace trace_processor
}  // namespace perfetto
