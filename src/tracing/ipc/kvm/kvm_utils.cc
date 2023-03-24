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

#include "src/tracing/ipc/kvm/kvm_utils.h"
#include <cstdlib>
#include <cstring>
#include <regex>
#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"

namespace perfetto {

namespace {
std::vector<std::string> SplitCmdline(const std::string& cmdline) {
  std::vector<std::string> results;
  size_t pos = 0;
  while (pos < cmdline.size()) {
    const char* str_begin = cmdline.c_str() + pos;
    size_t len = strlen(str_begin);
    results.emplace_back(str_begin, len);
    pos += len + 1;
  }

  return results;
}
}  // namespace

// static
KvmDebugDir& KvmDebugDir::GetInstance() {
  static KvmDebugDir* instance = new KvmDebugDir("/sys/kernel/debug/kvm");
  return *instance;
}

KvmDebugDir::KvmDebugDir(std::string kvm_debug_dir_path)
    : kvm_debug_dir_(kvm_debug_dir_path) {}

base::StatusOr<int64_t> KvmDebugDir::GetTscOffset(uint32_t context_id) {
  if (has_tsc_offset_for_context(context_id)) {
    return tsc_offsets_[context_id];
  }

  std::regex pid_regex(R"RAW((\d+)-\d+)RAW");
  std::cmatch matches;
  std::regex qemu_guest_cid_re(R"RAW(.*guest-cid=(\d+).*)RAW");

  auto cid_str = std::to_string(context_id);

  base::ScopedDir dir = base::ScopedDir(opendir(kvm_debug_dir_.c_str()));
  if (!dir)
    return base::ErrStatus("Failed to open the kvm debugfs dir, error: %s",
                           strerror(errno));

  for (auto* dir_entry = readdir(dir.get()); dir_entry;
       dir_entry = readdir(dir.get())) {
    auto dir_name = std::string(dir_entry->d_name);
    if (dir_name == "." || dir_name == ".." || dir_entry->d_type != DT_DIR)
      continue;
    if (!std::regex_match(dir_name.c_str(), matches, pid_regex))
      continue;

    char* end = nullptr;
    auto pid = matches[1].str();
    // FIXME hacky, check commandline for qemu and crosvm and check if there is
    // guest-cid=3 for qemu, or
    // --cid 3 for crosvm
    std::string cmdline;

    if (!base::ReadFile(std::string("/proc/") + pid + "/cmdline", &cmdline))
      continue;
    auto args = SplitCmdline(cmdline);
    bool found = false;
    for (size_t i = 0; i < args.size(); i++) {
      if (args[i] == "--cid" && i + 1 < args.size() && args[i + 1] == cid_str) {
        found = true;
        break;
      }

      if (std::regex_match(args[i].c_str(), matches, qemu_guest_cid_re) &&
          matches[1].str() == cid_str) {
        found = true;
        break;
      }
    }

    if (!found)
      continue;

    auto tsc_offset_path =
        kvm_debug_dir_ + "/" + dir_name + "/vcpu0/tsc-offset";
    std::string tsc_offset;
    if (!base::ReadFile(tsc_offset_path, &tsc_offset))
      continue;

    auto offset = std::strtoll(tsc_offset.c_str(), &end, 10);
    tsc_offsets_[context_id] = offset;
    return offset;
  }
  return base::ErrStatus("Unable to find the tsc offset for context ID %u",
                         context_id);
}

}  // namespace perfetto
