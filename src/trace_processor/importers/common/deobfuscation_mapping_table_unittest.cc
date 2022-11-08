/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include "src/trace_processor/importers/common/deobfuscation_mapping_table.h"
#include <string>
#include "perfetto/ext/base/flat_hash_map.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

using PackageId = DeobfuscationMappingTable::PackageId;

TEST(DeobfuscationMappingTable, EmptyTableByDefault) {
  DeobfuscationMappingTable table;
  EXPECT_EQ(table.TranslateClass("xyz"), base::nullopt);
  EXPECT_EQ(table.TranslateClass(PackageId{"app", 123}, "xyz"), base::nullopt);
}

TEST(DeobfuscationMappingTable, TranslateClassSingleInsert) {
  DeobfuscationMappingTable table;
  table.AddClassTranslation(PackageId{"app", 123}, "xyz", "class_X",
                            base::FlatHashMap<std::string, std::string>{});
  EXPECT_EQ(table.TranslateClass("xyz"), "class_X");
  EXPECT_EQ(table.TranslateClass(PackageId{"app", 123}, "xyz"), "class_X");
  EXPECT_EQ(table.TranslateClass(PackageId{"app", 124}, "xyz"), base::nullopt);
  EXPECT_EQ(table.TranslateClass(PackageId{"app", 123}, "abc"), base::nullopt);
}

TEST(DeobfuscationMappingTable, TranslateClassMultipleInsert) {
  DeobfuscationMappingTable table;
  table.AddClassTranslation(PackageId{"app1", 123}, "xyz", "class_X",
                            base::FlatHashMap<std::string, std::string>{});
  table.AddClassTranslation(PackageId{"app2", 123}, "xyz", "class_Y",
                            base::FlatHashMap<std::string, std::string>{});
  table.AddClassTranslation(PackageId{"app3", 123}, "abc", "class_A",
                            base::FlatHashMap<std::string, std::string>{});
  EXPECT_EQ(table.TranslateClass("xyz"), "class_X");
  EXPECT_EQ(table.TranslateClass("abc"), base::nullopt);
  EXPECT_EQ(table.TranslateClass(PackageId{"app1", 123}, "xyz"), "class_X");
  EXPECT_EQ(table.TranslateClass(PackageId{"app2", 123}, "xyz"), "class_Y");
  EXPECT_EQ(table.TranslateClass(PackageId{"app1", 123}, "abc"), base::nullopt);
}

TEST(DeobfuscationMappingTable, TranslateMember) {
  base::FlatHashMap<std::string, std::string> members;
  members["mmm1"] = "member_1";
  members["mmm2"] = "member_2";
  members["mmm3"] = "member_3";
  DeobfuscationMappingTable table;
  table.AddClassTranslation(PackageId{"app1", 123}, "xyz", "class_X",
                            std::move(members));
  EXPECT_EQ(table.TranslateMember(PackageId{"app1", 123}, "xyz", "mmm2"),
            "member_2");
  EXPECT_EQ(table.TranslateMember(PackageId{"app1", 123}, "xyz", "mmm4"),
            base::nullopt);
  EXPECT_EQ(table.TranslateMember(PackageId{"app1", 123}, "abc", "mmm2"),
            base::nullopt);
  EXPECT_EQ(table.TranslateMember(PackageId{"app1", 124}, "xyz", "mmm2"),
            base::nullopt);
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
