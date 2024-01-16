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
#include <cstdio>
#include <fstream>
#include <string>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/status_or.h"
#include "src/base/test/utils.h"
#include "src/trace_redaction/framework/context.h"
#include "src/trace_redaction/primitives/find_package_info/primitive.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::redaction {

namespace {

constexpr std::string_view kTracePath =
    "test/data/trace_redaction/jank_high_cpu.pftrace";

// Magic values that appear `kTracePath`.
constexpr uint64_t kKnownUid = 10217;
constexpr std::string_view kLowerName = "com.google.android.apps.nexuslauncher";
constexpr std::string_view kUpperName = "COM.GOOGLE.ANDROID.APPS.NEXUSLAUNCHER";

class FindPackageInfoIntegrationTest : public testing::Test {
 public:
  void SetUp() override;

  trace_redaction::Context context_;

  base::StatusOr<std::string> raw_buffer_ = base::ErrStatus("Value never set.");
};

void FindPackageInfoIntegrationTest::SetUp() {
  const std::basic_string<char> relative_path(kTracePath.cbegin(),
                                              kTracePath.cend());

  const auto& path = perfetto::base::GetTestDataPath(relative_path);

  base::ScopedFstream f(std::fopen(path.c_str(), "re"));

  std::string trace_proto;

  if (f && base::ReadFileStream(*f, &trace_proto)) {
    raw_buffer_ = std::move(trace_proto);
    return;
  }

  raw_buffer_ = base::ErrStatus("Failed to open/read the proto file.");
}

TEST_F(FindPackageInfoIntegrationTest, FindsByName) {
  ASSERT_TRUE(raw_buffer_.ok());

  context_.package_name = kLowerName;

  auto result = perfetto::trace_redaction::FindPackageInfo(
      &context_, &raw_buffer_.value());
  ASSERT_TRUE(result.ok());

  ASSERT_TRUE(context_.package_info.has_value());
  ASSERT_EQ(context_.package_info->uid(), kKnownUid);
  ASSERT_EQ(context_.package_info->name(), kLowerName);
}

// Regardless of the search name (context.package_name), the package info should
// always return the package name from the trace.
TEST_F(FindPackageInfoIntegrationTest, FindsByNameIgnoreCase) {
  ASSERT_TRUE(raw_buffer_.ok());

  context_.package_name = kUpperName;

  auto result = perfetto::trace_redaction::FindPackageInfo(
      &context_, &raw_buffer_.value());
  ASSERT_TRUE(result.ok());

  ASSERT_TRUE(context_.package_info.has_value());
  ASSERT_EQ(context_.package_info->uid(), kKnownUid);
  ASSERT_EQ(context_.package_info->name(), kLowerName);
}

}  // namespace
}  // namespace perfetto::redaction
