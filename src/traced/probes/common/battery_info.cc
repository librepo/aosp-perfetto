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

#include "src/traced/probes/common/battery_info.h"

#include <dirent.h>
#include <sys/types.h>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_utils.h"

namespace perfetto {

namespace {
base::Optional<int64_t> ReadFileAsInt64(std::string path) {
  std::string buf;
  if (!base::ReadFile(path, &buf))
    return base::nullopt;
  return strtol(buf.c_str(), nullptr, 10);
}
}  // Anonymous namespace

BatteryInfo::BatteryInfo(const char* power_supply_dir_path) {
  base::ScopedDir power_supply_dir(opendir(power_supply_dir_path));
  if (!power_supply_dir)
    return;

  for (auto* ent = readdir(power_supply_dir.get()); ent;
       ent = readdir(power_supply_dir.get())) {
    if (ent->d_name[0] == '.')
      continue;
    std::string dir_name =
        std::string(power_supply_dir_path) + "/" + ent->d_name;
    std::string buf;
    if (!base::ReadFile(dir_name + "/type", &buf) ||
        base::StripSuffix(buf, "\n") != "Battery")
      continue;
    buf.clear();
    if (!base::ReadFile(dir_name + "/present", &buf) ||
        base::StripSuffix(buf, "\n") != "1")
      continue;
    sysfs_battery_dirs_.push_back(dir_name);
  }
}
BatteryInfo::~BatteryInfo() = default;

size_t BatteryInfo::num_batteries() const {
  return sysfs_battery_dirs_.size();
}

base::Optional<int64_t> BatteryInfo::GetChargeCounterUah(size_t battery_idx) {
  PERFETTO_CHECK(battery_idx < sysfs_battery_dirs_.size());
  return ReadFileAsInt64(sysfs_battery_dirs_[battery_idx] + "/charge_now");
}

base::Optional<int64_t> BatteryInfo::GetCapacityPercent(size_t battery_idx) {
  PERFETTO_CHECK(battery_idx < sysfs_battery_dirs_.size());
  return ReadFileAsInt64(sysfs_battery_dirs_[battery_idx] + "/capacity");
}

base::Optional<int64_t> BatteryInfo::GetCurrentNowUa(size_t battery_idx) {
  PERFETTO_CHECK(battery_idx < sysfs_battery_dirs_.size());
  return ReadFileAsInt64(sysfs_battery_dirs_[battery_idx] + "/current_now");
}

base::Optional<int64_t> BatteryInfo::GetAverageCurrentUa(size_t battery_idx) {
  PERFETTO_CHECK(battery_idx < sysfs_battery_dirs_.size());
  return ReadFileAsInt64(sysfs_battery_dirs_[battery_idx] + "/current_avg");
}

}  // namespace perfetto
