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

#include "src/tools/dummyperf/pmu.h"

#include <sys/stat.h>
#include <unistd.h>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::perf {
namespace {
using DirList = std::map<std::string, bool>;

base::StatusOr<std::map<std::string, bool>> ListFiles(
    std::string root,
    bool follow_links = false) {
  if (!root.empty() && root.back() != '/') {
    root.push_back('/');
  }
  base::ScopedDir dir = base::ScopedDir(opendir(root.c_str()));
  if (!dir) {
    return base::ErrnoStatus("opendir");
  }
  std::map<std::string, bool> res;

  for (auto* dirent = readdir(dir.get()); dirent != nullptr;
       dirent = readdir(dir.get())) {
    if (strcmp(dirent->d_name, ".") == 0 || strcmp(dirent->d_name, "..") == 0) {
      continue;
    }
    if (dirent->d_type == DT_DIR) {
      res.emplace(dirent->d_name, true);
    } else if (dirent->d_type == DT_REG) {
      res.emplace(dirent->d_name, false);
    } else if (dirent->d_type == DT_LNK && follow_links) {
      char buf[PATH_MAX];
      std::string path = root + dirent->d_name;
      ssize_t size = readlink(path.c_str(), buf, sizeof(buf));
      if (size < 0) {
        return base::ErrnoStatus("readlink");
      }
      std::string target = root + std::string(buf, static_cast<size_t>(size));
      struct stat info;
      if (stat(target.c_str(), &info) != 0) {
        return base::ErrnoStatus("stat");
      }
      res.emplace(dirent->d_name, S_ISDIR(info.st_mode));
    }
  }

  return res;
}

bool HasDir(const DirList& dir_list, const std::string& dir_name) {
  auto it = dir_list.find(dir_name);
  return it != dir_list.end() && it->second == true;
}

bool HasFile(const DirList& dir_list, const std::string& file_name) {
  auto it = dir_list.find(file_name);
  return it != dir_list.end() && it->second == false;
}

bool IsPmu(const std::string pmu_path) {
  auto dir_list = ListFiles(pmu_path);
  if (!dir_list.ok()) {
    return false;
  }
  return HasFile(*dir_list, "type") && HasDir(*dir_list, "format") &&
         (HasFile(*dir_list, "cpumask") || HasFile(*dir_list, "cpus")) &&
         !HasFile(*dir_list, "events");
}

base::StatusOr<uint32_t> ReadType(const std::string& pmu_path) {
  std::string raw_type;
  if (!base::ReadFile(pmu_path + "/type", &raw_type)) {
    return base::ErrnoStatus("ReadType");
  }
  raw_type = base::TrimWhitespace(raw_type);
  if (std::optional<uint32_t> type = base::StringToUInt32(raw_type); type) {
    return *type;
  }
  return base::ErrStatus("PMU type is not an uint32");
}

base::StatusOr<PmuFormat::Config> ParseConfig(const std::string& raw_config) {
  if (raw_config == "config") {
    return PmuFormat::kConfig;
  }
  if (raw_config == "config1") {
    return PmuFormat::kConfig1;
  }
  if (raw_config == "config2") {
    return PmuFormat::kConfig2;
  }
  if (raw_config == "config3") {
    return PmuFormat::kConfig2;
  }
  return base::ErrStatus("Invalid config name: %s", raw_config.c_str());
}

struct Range {
  uint32_t first_value;
  uint32_t last_value;

  template <typename Callback>
  void ForEach(Callback cb) const {
    for (uint32_t v = first_value;; ++v) {
      cb(v);
      if (v == last_value) {
        break;
      }
    }
  }
};

base::StatusOr<Range> ParseRange(const std::string& raw_range) {
  Range range;
  auto idx = raw_range.find('-');

  std::optional<uint32_t> value =
      base::StringToUInt32(raw_range.substr(0, idx)).value_or(64);
  if (!value) {
    return base::ErrStatus("Invalid range in format string: %s",
                           raw_range.c_str());
  }
  range.first_value = *value;
  if (idx == std::string::npos) {
    range.last_value = range.first_value;
    return std::move(range);
  }

  if (idx + 1 == raw_range.size()) {
    return base::ErrStatus("Invalid range in format string: %s",
                           raw_range.c_str());
  }

  value = base::StringToUInt32(raw_range.substr(idx + 1));
  if (!value || *value < range.first_value) {
    return base::ErrStatus("Invalid range in format string: %s",
                           raw_range.c_str());
  }
  range.last_value = *value;

  return std::move(range);
}

base::StatusOr<uint64_t> ParseMask(const std::string& raw_maks) {
  uint64_t mask = 0;
  for (const std::string& raw_range : base::SplitString(raw_maks, ",")) {
    ASSIGN_OR_RETURN(Range range, ParseRange(raw_range));
    if (range.last_value > 64) {
      return base::ErrStatus("Invalid mark range: %s", raw_range.c_str());
    }
    uint64_t length = range.last_value - range.first_value + 1;

    mask |= ((~((~uint64_t(0)) << length)) << range.first_value);
  }
  return mask;
}

base::StatusOr<PmuFormat> ParseFormat(const std::string& raw_format) {
  PmuFormat pmu_format;
  auto idx = raw_format.find(':');
  if (idx == std::string::npos) {
    return base::ErrStatus("Invalid format string: %s", raw_format.c_str());
  }
  std::string name = raw_format.substr(0, idx);
  ASSIGN_OR_RETURN(pmu_format.config, ParseConfig(name));
  std::string raw_mask = raw_format.substr(idx + 1);
  ASSIGN_OR_RETURN(pmu_format.mask, ParseMask(raw_mask));
  return pmu_format;
}

base::StatusOr<std::map<std::string, PmuFormat>> ReadFormat(
    const std::string& pmu_path) {
  std::map<std::string, PmuFormat> res;
  std::string root = pmu_path + "/format/";
  ASSIGN_OR_RETURN(DirList dir_list, ListFiles(root));
  for (const auto& [name, is_dir] : dir_list) {
    if (is_dir) {
      continue;
    }
    std::string raw_format;
    if (!base::ReadFile(root + name, &raw_format)) {
      return base::ErrnoStatus("ReadFormat");
    }
    raw_format = base::TrimWhitespace(raw_format);
    ASSIGN_OR_RETURN(res[name], ParseFormat(raw_format));
  }
  return std::move(res);
}

base::StatusOr<std::set<uint32_t>> ReadCpuMask(const std::string& pmu_path) {
  std::set<uint32_t> cpus;
  std::string raw;
  if (!base::ReadFile(pmu_path + "/cpumask", &raw)) {
    return base::ErrnoStatus("ReadCpuMask");
  }
  raw = base::TrimWhitespace(raw);
  for (const std::string& raw_cpu : base::SplitString(raw, ",")) {
    auto cpu = base::StringToUInt32(raw_cpu);
    if (!cpu) {
      return base::ErrStatus("Invalid cpumask: %s", raw.c_str());
    }
    cpus.insert(*cpu);
  }
  return std::move(cpus);
}

base::StatusOr<std::set<uint32_t>> ReadCpus(const std::string& pmu_path) {
  std::set<uint32_t> cpus;
  std::string raw;
  if (!base::ReadFile(pmu_path + "/cpus", &raw)) {
    return base::ErrnoStatus("ReadCpus");
  }
  raw = base::TrimWhitespace(raw);
  for (const std::string& raw_cpu : base::SplitString(raw, ",")) {
    ASSIGN_OR_RETURN(Range range, ParseRange(raw_cpu));
    range.ForEach([&cpus](uint32_t v) { cpus.insert(v); });
  }
  return std::move(cpus);
}

base::StatusOr<Pmu> ReadPmu(const std::string& pmu_path) {
  Pmu pmu;
  pmu.path = pmu_path;
  ASSIGN_OR_RETURN(pmu.type, ReadType(pmu_path));
  ASSIGN_OR_RETURN(pmu.format, ReadFormat(pmu_path));
  auto cpus = ReadCpuMask(pmu_path);
  if (!cpus.ok()) {
    cpus = ReadCpus(pmu_path);
  }
  ASSIGN_OR_RETURN(pmu.cpu_mask, std::move(cpus));

  return pmu;
}

}  // namespace

base::StatusOr<std::map<std::string, Pmu>> CollectPmu(std::string root) {
  ASSIGN_OR_RETURN(DirList dir_list, ListFiles(root, true));

  if (!root.empty() && root.back() != '/') {
    root.push_back('/');
  }

  std::map<std::string, Pmu> pmus;
  for (const auto& [name, is_dir] : dir_list) {
    if (!is_dir) {
      continue;
    }
    std::string pmu_path = root + name;
    if (!IsPmu(pmu_path)) {
      continue;
    }
    ASSIGN_OR_RETURN(pmus[name], ReadPmu(pmu_path));
  }
  return std::move(pmus);
}

base::Status Pmu::SetConfig(const std::map<std::string, uint64_t>& settings,
                            perf_event_attr& attr) const {
  for (const auto& setting : settings) {
    const std::string& name = setting.first;
    const uint64_t value = setting.second;
    auto it = format.find(name);
    if (it == format.end()) {
      return base::ErrStatus("Unknown setting: %s", name.c_str());
    }

    ASSIGN_OR_RETURN(uint64_t config, it->second.ToConfig(value));

    switch (it->second.config) {
      case PmuFormat::kConfig:
        attr.config |= config;
        break;
      case PmuFormat::kConfig1:
        attr.config1 |= config;
        break;
      case PmuFormat::kConfig2:
        attr.config2 |= config;
        break;
      case PmuFormat::kConfig3:
        attr.config3 |= config;
        break;
    }
  }
  return base::OkStatus();
}

base::StatusOr<uint64_t> PmuFormat::ToConfig(uint64_t value) const {
  uint64_t res = 0;
  for (uint64_t idx = 1; value != 0; idx <<= 1) {
    if (idx == 0) {
      return base::ErrStatus("Value can not be stored in mask: %s",
                             base::Uint64ToHexString(mask).c_str());
    }
    if (idx & mask) {
      res |= (value & idx);
      value &= ~idx;
    } else {
      value <<= 1;
    }
  }
  return res;
}

}  // namespace perfetto::perf
