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

#include <dirent.h>
#include <src/base/test/utils.h>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/hash.h"
#include "test/gtest_and_gmock.h"

#include <cstring>
#include <fstream>

#include "src/traceconv/pprof_reader.h"
#include "src/traceconv/trace_to_profile.h"

namespace perfetto::trace_to_pprof {

bool static is_regular_file(const std::string& path) {
  struct stat stat_buf {};
  if (stat(path.c_str(), &stat_buf) == 0) {
    return S_ISREG(stat_buf.st_mode);
  }
  return false;
}

std::string static get_first_file_path(const std::string& directory_name) {
  DIR* dir = opendir(directory_name.c_str());

  if (dir == nullptr) {
    PERFETTO_DFATAL("Failed to open directory: %s\n", directory_name.c_str());
    return "";
  }

  dirent* entry;
  while ((entry = readdir(dir)) != nullptr) {
    const std::string file_name = entry->d_name;
    if (file_name != "." && file_name != "..") {
      const std::string full_path = directory_name + "/" + file_name;

      if (is_regular_file(full_path)) {
        closedir(dir);
        return full_path;
      }
    }
  }

  closedir(dir);
  PERFETTO_DFATAL("No regular files found in directory: %s\n",
                  directory_name.c_str());
  return "";
}

static std::string convert_trace_to_pprof(const std::string& input_file_name) {
  std::vector<uint64_t> timestamps;

  std::istream* input_stream;
  std::ifstream file_istream;

  file_istream.open(input_file_name, std::ios_base::in | std::ios_base::binary);

  if (!file_istream.is_open())
    PERFETTO_FATAL("Could not open input file %s", input_file_name.c_str());
  input_stream = &file_istream;

  std::stringstream ss;
  std::ostream os(ss.rdbuf());

  trace_to_text::TraceToJavaHeapProfile(input_stream, &os, 0, timestamps,
                                        false);

  std::string output_directory =
      ss.str().substr(std::strlen("Wrote profiles to "));

  output_directory.erase(
      std::find_if(output_directory.rbegin(), output_directory.rend(),
                   [](const unsigned char ch) { return !std::isspace(ch); })
          .base(),
      output_directory.end());

  return get_first_file_path(output_directory);
}

static std::string get_input_file_name() {
  const std::string input_file_name =
      base::GetTestDataPath("test/data/system-server-heap-graph-new.pftrace");
  return input_file_name;
}

class TraceToPprofTest : public ::testing::Test {
 public:
  pprof::PprofProfileReader* pprof = nullptr;

  void SetUp() override {
#if PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID)
    GTEST_SKIP() << "do not run traceconv tests on Android target";
#endif

    const std::string converted_file =
        convert_trace_to_pprof(get_input_file_name());

    pprof = new pprof::PprofProfileReader(converted_file);
  }

  void TearDown() override { delete pprof; };
};

TEST_F(TraceToPprofTest, AllocationCountForClass) {
  const auto activity_samples =
      pprof->get_samples("android.content.pm.parsing.component.ParsedActivity");
  const auto value_index =
      pprof->get_sample_value_index("Total allocation count");
  uint64_t total = 0;

  for (auto sample : activity_samples) {
    total += sample.values[value_index];
  }

  EXPECT_EQ(total, 5108U);
}

TEST_F(TraceToPprofTest, AllocationSizeForClass) {
  const auto activity_samples =
      pprof->get_samples("android.content.pm.parsing.component.ParsedActivity");
  const auto value_index =
      pprof->get_sample_value_index("Total allocation size");
  uint64_t total = 0;

  for (auto sample : activity_samples) {
    total += sample.values[value_index];
  }

  EXPECT_EQ(total, 817280U);
}

TEST_F(TraceToPprofTest, ActivitySampleCount) {
  const auto activity_samples =
      pprof->get_samples("android.content.pm.parsing.component.ParsedActivity");

  EXPECT_EQ(activity_samples.size(), 5U);
}

TEST_F(TraceToPprofTest, TotalSampleCount) {
  const uint64_t sample_count = pprof->get_sample_count();
  EXPECT_EQ(sample_count, 83256U);
}

TEST_F(TraceToPprofTest, LocationFunctionNames) {
  const auto samples =
      pprof->get_samples("android.content.pm.parsing.component.ParsedActivity");
  std::vector<std::vector<std::string>> samples_function_names;
  for (const auto& sample : samples) {
    samples_function_names.push_back(pprof->get_sample_function_names(sample));
  }

  const std::vector<std::string> expected_function_names = {
      "android.content.pm.parsing.component.ParsedActivity",
      "java.lang.Object[]",
      "java.util.ArrayList",
      "com.android.server.pm.parsing.pkg.PackageImpl",
      "com.android.server.pm.PackageSetting",
      "java.lang.Object[]",
      "android.util.ArrayMap",
      "com.android.server.pm.Settings",
      "com.android.server.pm.PackageManagerService [ROOT_JNI_GLOBAL]"};

  EXPECT_THAT(samples_function_names,
              testing::Contains(expected_function_names));
}
}  // namespace perfetto::trace_to_pprof
