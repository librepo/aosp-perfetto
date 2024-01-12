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
#include "src/trace_redaction/primitives/inflate_compact_sched_intern_table/inflate_working_state.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_redaction {

TEST(InflateWorkingState, ExpandsInternTableToMatchCommTable) {
  std::vector<std::string> intern_table = {"row 1"};

  std::vector<uint32_t> comm = {0, 0, 0, 0};

  InflateWorkingState state;

  state.Begin(intern_table);
  state.Remap(&comm);
  state.End(&intern_table);

  ASSERT_EQ(comm.size(), intern_table.size());
}

TEST(InflateWorkingState, EachCommGetsItsOwnRow) {
  std::vector<std::string> intern_table = {"row 1"};

  std::vector<uint32_t> comm = {0, 0, 0, 0};

  InflateWorkingState state;

  state.Begin(intern_table);
  state.Remap(&comm);
  state.End(&intern_table);

  ASSERT_EQ(comm.size(), 4u);
  ASSERT_EQ(intern_table.size(), 4u);

  // Each row will have the same string.
  ASSERT_EQ(comm[0], 0u);
  ASSERT_EQ(intern_table[0], "row 1");

  ASSERT_EQ(comm[1], 1u);
  ASSERT_EQ(intern_table[1], "row 1");

  ASSERT_EQ(comm[2], 2u);
  ASSERT_EQ(intern_table[2], "row 1");

  ASSERT_EQ(comm[3], 3u);
  ASSERT_EQ(intern_table[3], "row 1");
}

TEST(InflateWorkingState, MultipleCommTablesActsLikeOneTable) {
  std::vector<std::string> intern_table = {"row 1", "row 2"};

  std::vector<uint32_t> comm_1 = {
      0,
      0,
  };

  std::vector<uint32_t> comm_2 = {
      1,
      1,
  };

  InflateWorkingState state;

  state.Begin(intern_table);
  state.Remap(&comm_1);
  state.Remap(&comm_2);
  state.End(&intern_table);

  ASSERT_EQ(comm_1.size() + comm_2.size(), intern_table.size());

  ASSERT_EQ(comm_1[0], 0u);
  ASSERT_EQ(intern_table[0], "row 1");

  ASSERT_EQ(comm_1[1], 1u);
  ASSERT_EQ(intern_table[1], "row 1");

  ASSERT_EQ(comm_2[0], 2u);
  ASSERT_EQ(intern_table[2], "row 2");

  ASSERT_EQ(comm_2[1], 3u);
  ASSERT_EQ(intern_table[3], "row 2");
}

}  // namespace perfetto::trace_redaction
