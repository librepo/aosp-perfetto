/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include <cstdint>
#include <string>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "src/base/test/utils.h"
#include "src/trace_redaction/primitives/deflate_compact_sched_intern_table/deflate_working_state.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_redaction {

TEST(DeflateWorkingState, DropsDuplicateLines) {
  std::vector<std::string> intern_table = {
      "A",
      "A",
      "B",
      "B",
  };

  std::vector<uint32_t> comm = {0, 1, 2, 3};

  DeflateWorkingState state;

  state.Begin(intern_table);
  state.Pack(&comm);
  state.End(&intern_table);

  // Order is undefined, sort them to make testing easier.
  std::sort(intern_table.begin(), intern_table.end());

  // ["A", "A", "B", "B"] -> ["A", "B"]
  ASSERT_EQ(intern_table.size(), 2u);
  ASSERT_EQ(intern_table[0], "A");
  ASSERT_EQ(intern_table[1], "B");
}

/**
 * Dropping unused lines is non-trivial and doesn't provide a lot. Instead
 * of relying on this to drop unused lines, change them to a common "invalid"
 * entry, allowing them to get merged into one value.
 */
TEST(DeflateWorkingState, DoesntDropUnusedLines) {
  std::vector<std::string> intern_table = {"A", "B", "C"};

  std::vector<uint32_t> comm = {0, 1};

  DeflateWorkingState state;

  state.Begin(intern_table);
  state.Pack(&comm);
  state.End(&intern_table);

  // Order is undefined, sort them to make testing easier.
  std::sort(intern_table.begin(), intern_table.end());

  ASSERT_EQ(intern_table.size(), 3u);
  ASSERT_EQ(intern_table[0], "A");
  ASSERT_EQ(intern_table[1], "B");
  ASSERT_EQ(intern_table[2], "C");
}

TEST(DeflateWorkingState, OrderDoesntChangePacking) {
  // Intern table's order is no grouped (all "A" don't come before all "B").
  std::vector<std::string> intern_table = {"A", "B", "A", "B"};

  std::vector<uint32_t> comm = {
      0,  // "A"
      2,  // "A"
      1,  // "B"
      3   // "B"
  };

  DeflateWorkingState state;

  state.Begin(intern_table);
  state.Pack(&comm);
  state.End(&intern_table);

  ASSERT_EQ(comm.size(), 4u);

  ASSERT_EQ(comm[0], 0u);
  ASSERT_EQ(comm[1], 0u);
  ASSERT_EQ(comm[2], 1u);
  ASSERT_EQ(comm[3], 1u);
}

}  // namespace perfetto::trace_redaction
