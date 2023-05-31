/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "perfetto/ext/base/source_location.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace base {
namespace {

static constexpr char kFileName[] = "";

static constexpr std::string_view kTestStr = R"(SELECT * FROM slice;
^ SELECT *
  FROM counter;
)";

TEST(SourceLocationUnittest, FromOffsetInString) {
  ASSERT_EQ(SourceLocation::FromSourceAndOffset(
                kTestStr, kTestStr.find("SELECT"), kFileName),
            SourceLocation(kFileName, 1, 1));
  ASSERT_EQ(SourceLocation::FromSourceAndOffset(kTestStr, kTestStr.find("*"),
                                                kFileName),
            SourceLocation(kFileName, 1, 8));
  ASSERT_EQ(SourceLocation::FromSourceAndOffset(kTestStr, kTestStr.find("\n"),
                                                kFileName),
            SourceLocation(kFileName, 1, 21));
  ASSERT_EQ(SourceLocation::FromSourceAndOffset(kTestStr, kTestStr.find("^"),
                                                kFileName),
            SourceLocation(kFileName, 2, 1));
  ASSERT_EQ(SourceLocation::FromSourceAndOffset(
                kTestStr, kTestStr.rfind("SELECT"), kFileName),
            SourceLocation(kFileName, 2, 3));
}

TEST(SourceLocationUnittest, RelativeTo) {
  SourceLocation sstr_start(kFileName, 2, 3);
  SourceLocation rel_counter(kFileName, 2, 7);
  SourceLocation rel_star(kFileName, 1, 8);

  ASSERT_EQ(rel_star.RelativeTo(sstr_start), SourceLocation(kFileName, 2, 10));
  ASSERT_EQ(rel_counter.RelativeTo(sstr_start),
            SourceLocation(kFileName, 3, 7));
  ASSERT_EQ(rel_counter.RelativeTo(rel_star), SourceLocation(kFileName, 2, 7));
}

}  // namespace
}  // namespace base
}  // namespace perfetto
