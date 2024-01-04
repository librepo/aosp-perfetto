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
#include "protos/perfetto/trace/trace.gen.h"
#include "src/base/test/utils.h"
#include "src/trace_redaction/framework/context.h"
#include "src/trace_redaction/primitives/find_package_info/primitive.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::redaction {

namespace {

/**
 * "jank_high_cpu.trimmed.pftrace" is a trimmed down trace. It has been trimmed
 * down to 5 MB. When larger, the tests took too long to run.
 */
constexpr std::string_view kTracePath =
    "test/data/trace_redaction/jank_high_cpu.trimmed.pftrace";

// Magic values that appear `kTracePath`.
constexpr int32_t kKnownUid = 10217;
constexpr std::string_view kKnownName = "com.google.android.apps.nexuslauncher";
constexpr std::string_view kKnownNameUpper =
    "COM.GOOGLE.ANDROID.APPS.NEXUSLAUNCHER";

base::StatusOr<std::string> LoadProto() {
  const std::basic_string<char> relative_path(kTracePath.cbegin(),
                                              kTracePath.cend());

  const auto& path = perfetto::base::GetTestDataPath(relative_path);

  base::ScopedFstream f(std::fopen(path.c_str(), "re"));

  if (!f) {
    return base::ErrStatus("Failed to open proto file.");
  }

  std::string trace_proto;

  if (!base::ReadFileStream(*f, &trace_proto)) {
    return base::ErrStatus("Failed to read proto file.");
  }

  return trace_proto;
}

}  // namespace

TEST(FindPackageInfo, FindsByName) {
  auto proto = LoadProto();
  ASSERT_TRUE(proto.ok());

  protos::gen::Trace trace;
  ASSERT_TRUE(trace.ParseFromString(proto.value()));

  trace_redaction::Context context;
  context.package_name = kKnownName;

  auto result = perfetto::trace_redaction::FindPackageInfo(&context, &trace);
  ASSERT_TRUE(result.ok());

  ASSERT_TRUE(context.package_info.has_value());
  ASSERT_EQ(context.package_info->uid(), kKnownUid);
  ASSERT_EQ(context.package_info->name(), kKnownName);
}

// Regardless of the search name (context.package_name), the package info should
// always return the package name from the trace.
TEST(FindPackageInfo, FindsByNameIgnoreCase) {
  auto proto = LoadProto();
  ASSERT_TRUE(proto.ok());

  protos::gen::Trace trace;
  ASSERT_TRUE(trace.ParseFromString(proto.value()));

  trace_redaction::Context context;
  context.package_name = kKnownNameUpper;

  auto result = perfetto::trace_redaction::FindPackageInfo(&context, &trace);
  ASSERT_TRUE(result.ok());

  ASSERT_TRUE(context.package_info.has_value());
  ASSERT_EQ(context.package_info->uid(), kKnownUid);
  ASSERT_EQ(context.package_info->name(), kKnownName);
}

}  // namespace perfetto::redaction
