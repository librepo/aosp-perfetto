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

#include "src/trace_processor/trace_sorter_queue.h"

#include "buildtools/googletest/googletest/include/gtest/gtest.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace util {
namespace {

class MemBlocksTest : public VariadicVector {
 protected:
  MemBlocksTest() {}
}

TEST_F(MemBlocksTest, Basic) {
}

}  // namespace
}  // namespace util
}  // namespace trace_processor
}  // namespace perfetto
