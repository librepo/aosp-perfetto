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

#include "find_package_info.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/status_or.h"
#include "src/base/test/utils.h"
#include "src/trace_redaction/framework/context.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_redaction {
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

TEST_F(FindPackageInfoIntegrationTest, FindsName) {
  ASSERT_TRUE(raw_buffer_.ok());

  protos::pbzero::Trace::Decoder decoder(raw_buffer_.value());

  Context context;
  context.package_name = kLowerName;

  FindPackageInfo builder;

  auto result = builder.Invoke(decoder, &context);

  ASSERT_TRUE(result.ok());
  ASSERT_TRUE(context.package_uid.has_value());
  ASSERT_EQ(context.package_uid, kKnownUid);
}

// Regardless of the search name (context.package_name), the package info should
// always return the package name from the trace.
TEST_F(FindPackageInfoIntegrationTest, FindsNameIgnoreCase) {
  ASSERT_TRUE(raw_buffer_.ok());

  protos::pbzero::Trace::Decoder decoder(raw_buffer_.value());

  Context context;
  context.package_name = kUpperName;

  FindPackageInfo builder;

  auto result = builder.Invoke(decoder, &context);

  ASSERT_TRUE(result.ok());
  ASSERT_TRUE(context.package_uid.has_value());
  ASSERT_EQ(context.package_uid, kKnownUid);
}

TEST_F(FindPackageInfoIntegrationTest,
       ReturnsErrorWhenPackageNameIsNotInContext) {
  ASSERT_TRUE(raw_buffer_.ok());

  protos::pbzero::Trace::Decoder decoder(raw_buffer_.value());

  Context context;
  // Do not set the context's package name.

  FindPackageInfo builder;

  auto result = builder.Invoke(decoder, &context);

  ASSERT_FALSE(result.ok());
}

TEST_F(FindPackageInfoIntegrationTest, ReturnsErrorWhenPackageNameIsNotFound) {
  ASSERT_TRUE(raw_buffer_.ok());

  protos::pbzero::Trace::Decoder decoder(raw_buffer_.value());

  Context context;
  context.package_name = "package-name-not-in-trace";

  FindPackageInfo builder;

  auto result = builder.Invoke(decoder, &context);

  ASSERT_FALSE(result.ok());
}

}  // namespace
}  // namespace perfetto::trace_redaction
