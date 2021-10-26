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

#include "src/perfetto_cmd/unit_parser.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace {

TEST(UnitParserTest, ConvertTimeToMs) {
  EXPECT_EQ(ConvertTimeToMs(""), 0u);
  EXPECT_EQ(ConvertTimeToMs("0"), 0u);
  EXPECT_EQ(ConvertTimeToMs("0ms"), 0u);
  EXPECT_EQ(ConvertTimeToMs("0s"), 0u);
  EXPECT_EQ(ConvertTimeToMs("10ms"), 10u);
  EXPECT_EQ(ConvertTimeToMs("10s"), 10u * 1000u);
  EXPECT_EQ(ConvertTimeToMs("10m"), 10u * 60u * 1000u);
  EXPECT_EQ(ConvertTimeToMs("10h"), 10u * 60u * 60u * 1000u);
  EXPECT_EQ(ConvertTimeToMs("a"), base::nullopt);
  EXPECT_EQ(ConvertTimeToMs("10a"), base::nullopt);
  EXPECT_EQ(ConvertTimeToMs("10ams"), base::nullopt);
  EXPECT_EQ(ConvertTimeToMs("1"), base::nullopt);
}

TEST(UnitParserTest, ConvertSizeToKb) {
  EXPECT_EQ(ConvertSizeToKb(""), 0u);
  EXPECT_EQ(ConvertSizeToKb("0"), 0u);
  EXPECT_EQ(ConvertSizeToKb("0kb"), 0u);
  EXPECT_EQ(ConvertSizeToKb("0mb"), 0u);
  EXPECT_EQ(ConvertSizeToKb("10kb"), 10u);
  EXPECT_EQ(ConvertSizeToKb("10mb"), 10u * 1024u);
  EXPECT_EQ(ConvertSizeToKb("10gb"), 10u * 1024u * 1024u);
  EXPECT_EQ(ConvertSizeToKb("10k"), 10u);
  EXPECT_EQ(ConvertSizeToKb("10m"), 10u * 1024u);
  EXPECT_EQ(ConvertSizeToKb("10g"), 10u * 1024u * 1024u);
  EXPECT_EQ(ConvertSizeToKb("a"), base::nullopt);
  EXPECT_EQ(ConvertSizeToKb("b"), base::nullopt);
  EXPECT_EQ(ConvertSizeToKb("10a"), base::nullopt);
  EXPECT_EQ(ConvertSizeToKb("10b"), base::nullopt);
  EXPECT_EQ(ConvertSizeToKb("10akb"), base::nullopt);
  EXPECT_EQ(ConvertSizeToKb("1"), base::nullopt);
}

}  // namespace
}  // namespace perfetto
