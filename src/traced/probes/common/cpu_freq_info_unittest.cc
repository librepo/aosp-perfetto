/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "src/traced/probes/common/cpu_freq_info.h"

#include <dirent.h>

#include "perfetto/ext/base/temp_file.h"
#include "test/gtest_and_gmock.h"

using ::testing::ElementsAre;
using ::testing::Invoke;
using ::testing::Return;

namespace perfetto {
namespace {

const char kMockCpuFrequenciesAndroidLittleCore[] = R"(
300000 576000 748800 998400 1209600 1324800 1516800 1612800 1708800 )";

const char kMockCpuFrequenciesAndroidBigCore[] = R"(
300000 652800 825600 979200 1132800 1363200 1536000 1747200 1843200 1996800 )";

class TestCpuFreqInfo : public CpuFreqInfo {
 public:
  MOCK_METHOD0(OpenCpuDir, base::ScopedDir());
  MOCK_METHOD1(ReadFile, std::string(std::string));
};

class CpuFreqInfoTest : public ::testing::Test {
 protected:
  std::unique_ptr<TestCpuFreqInfo> GetCpuFreqInfo() {
    return std::unique_ptr<TestCpuFreqInfo>(new TestCpuFreqInfo());
  }
};

TEST_F(CpuFreqInfoTest, CpuFreqInfo) {
  auto cpu_freq_info = GetCpuFreqInfo();

  auto fake_cpu_dir = base::TempDir::Create();
  std::string cpu0_path = fake_cpu_dir.path() + "/cpu0";
  mkdir(cpu0_path.c_str(), 0755);
  std::string cpu1_path = fake_cpu_dir.path() + "/cpu1";
  mkdir(cpu1_path.c_str(), 0755);
  std::string cpufreq_path = fake_cpu_dir.path() + "/cpufreq";
  mkdir(cpufreq_path.c_str(), 0755);
  std::string power_path = fake_cpu_dir.path() + "/power";
  mkdir(power_path.c_str(), 0755);

  EXPECT_CALL(*cpu_freq_info, OpenCpuDir())
      .WillRepeatedly(Invoke([&fake_cpu_dir] {
        return base::ScopedDir(opendir(fake_cpu_dir.path().c_str()));
      }));
  auto cpu_freq_path = [](uint32_t cpu) {
    return "/sys/devices/system/cpu/cpu" + std::to_string(cpu) +
           "/cpufreq/scaling_available_frequencies";
  };
  EXPECT_CALL(*cpu_freq_info, ReadFile(cpu_freq_path(0u)))
      .WillOnce(Return(kMockCpuFrequenciesAndroidLittleCore));
  EXPECT_CALL(*cpu_freq_info, ReadFile(cpu_freq_path(1u)))
      .WillOnce(Return(kMockCpuFrequenciesAndroidBigCore));

  cpu_freq_info->Initialize();

  EXPECT_EQ(cpu_freq_info->GetCpuCount(), 2u);
  EXPECT_THAT(cpu_freq_info->GetFreqs(0u),
              ElementsAre(300000, 576000, 748800, 998400, 1209600, 1324800,
                          1516800, 1612800, 1708800));
  EXPECT_THAT(cpu_freq_info->GetFreqs(1u),
              ElementsAre(300000, 652800, 825600, 979200, 1132800, 1363200,
                          1536000, 1747200, 1843200, 1996800));
  EXPECT_THAT(cpu_freq_info->GetFreqs(100u), ElementsAre());

  EXPECT_EQ(cpu_freq_info->GetCpuFreqIndex(0u, 300000u), 1u);
  EXPECT_EQ(cpu_freq_info->GetCpuFreqIndex(0u, 748800u), 3u);
  EXPECT_EQ(cpu_freq_info->GetCpuFreqIndex(1u, 300000u), 10u);
  EXPECT_EQ(cpu_freq_info->GetCpuFreqIndex(1u, 1996800u), 19u);
  EXPECT_EQ(cpu_freq_info->GetCpuFreqIndex(1u, 5u), 0u);

  rmdir(cpu0_path.c_str());
  rmdir(cpu1_path.c_str());
  rmdir(cpufreq_path.c_str());
  rmdir(power_path.c_str());
}

}  // namespace
}  // namespace perfetto
