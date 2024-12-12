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

#include "src/tools/dummyperf/mmap.h"
#include <linux/perf_event.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <optional>
#include <string>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/tools/dummyperf/elf.h"
#include "src/trace_processor/util/status_macros.h"
#include "src/trace_processor/util/zip_reader.h"

namespace perfetto::perf {
namespace {

struct mmap2_record {
  perf_event_header header;
  uint32_t pid;
  uint32_t tid;
  uint64_t addr;
  uint64_t len;
  uint64_t pgoff;
  static constexpr size_t kMaxBuildIdSize = 20;
  uint8_t build_id_size;
  uint8_t reserved_1;
  uint16_t reserved_2;
  char build_id_buf[kMaxBuildIdSize];
  uint32_t prot;
  uint32_t flags;
};

std::optional<std::string> GetBuildId(const std::string& path,
                                      mmap2_record& record) {
  if (path.empty() || path[0] != '/') {
    return std::nullopt;
  }

  if (auto elf = trace_processor::Elf::Load(path); elf.ok()) {
    if (auto build_id = (*elf)->ReadBuildId(); build_id.ok()) {
      return *build_id;
    }
  }

  if (!base::EndsWith(path, ".apk")) {
    return std::nullopt;
  }

  std::string content;
  if (!base::ReadFile(path, &content)) {
    return std::nullopt;
  }

  trace_processor::util::ZipReader zip;
  if (!zip.Parse(trace_processor::TraceBlobView(
                     trace_processor::TraceBlob::CopyFrom(content.data(),
                                                          content.size())))
           .ok()) {
    return std::nullopt;
  }

  std::cout << path << std::endl;
  for (const auto& f : zip.files()) {
    if (record.pgoff == f.file_offset()) {
      std::cout << "match" << std::endl;
      if (auto elf =
              trace_processor::Elf::Read(path, f.compressed_data().copy());
          elf.ok()) {
        if (auto build_id = (*elf)->ReadBuildId(); build_id.ok()) {
          std::cout << "Found id: " <<  base::ToHex(*build_id) <<std::endl;
          record.pgoff = 0;
          return *build_id;
        } else {
          std::cout << "Reading build id failed: "
                    << build_id.status().message() << std::endl;
        }
      } else {
        std::cout << "Reading build id failed: " << elf.status().message()
                  << std::endl;
      }
    }
  }

  return std::nullopt;
}

bool SkipSpaces(char** ptr) {
  bool res = false;
  while (**ptr == ' ') {
    ++(*ptr);
    res = true;
  }
  return res;
}

base::StatusOr<uint32_t> GetPidForTid(uint32_t tid) {
  std::string content;
  auto path = "/proc/" + std::to_string(tid) + "/status";
  if (!base::ReadFile(path, &content)) {
    return base::ErrStatus("Failed to read %s", path.c_str());
  }

  for (const std::string& line : base::SplitString(content, "\n")) {
    if (!base::StartsWith(line, "Tgid:")) {
      continue;
    }
    auto pos = line.find('\t');
    if (pos == std::string::npos) {
      continue;
    }
    auto pid = base::CStringToUInt32(line.c_str() + pos);
    if (pid) {
      return *pid;
    }
  }
  return base::ErrStatus("Could not determine pid");
}

std::optional<std::vector<uint8_t>> ParseLine(std::string line, uint32_t tid) {
  PERFETTO_CHECK(!line.empty());
  // makes our life parsing easier (most string function where we search
  // something automatically stop at null chars.)
  line[line.size() - 1] = 0;
  char* ptr = line.data();

  mmap2_record record;
  memset(&record, 0, sizeof(mmap2_record));
  record.header = {PERF_RECORD_MMAP2,
                   PERF_RECORD_MISC_MMAP_BUILD_ID | PERF_RECORD_MISC_USER, 0};
  auto pid = GetPidForTid(tid);
  if (!pid.ok()) {
    return std::nullopt;
  }
  record.tid = tid;
  record.pid = *pid;

  char* end;
  // Start address
  record.addr = strtoull(ptr, &end, 16);
  if (end == ptr || *end != '-') {
    return std::nullopt;
  }
  ptr = end + 1;

  // End address
  uint64_t end_addr = strtoull(ptr, &end, 16);
  record.len = end_addr - record.addr;
  if (end == ptr) {
    return std::nullopt;
  }
  ptr = end;
  if (!SkipSpaces(&ptr)) {
    return std::nullopt;
  }
  // Flags

  if (*ptr != 'r' && *ptr != '-') {
    return std::nullopt;
  }
  ptr++;
  if (*ptr != 'w' && *ptr != '-') {
    return std::nullopt;
  }
  ptr++;
  bool is_executable = false;
  if (*ptr == 'x') {
    is_executable = true;
  } else if (*ptr != '-') {
    return std::nullopt;
  }
  ptr++;
  if (*ptr != 'p' && *ptr != 's') {
    return std::nullopt;
  }
  ptr++;
  if (!SkipSpaces(&ptr)) {
    return std::nullopt;
  }
  // pgoff
  record.pgoff = strtoull(ptr, &end, 16);
  if (end == ptr) {
    return std::nullopt;
  }
  ptr = end;
  if (!SkipSpaces(&ptr)) {
    return std::nullopt;
  }

  // major:minor
  strtoull(ptr, &end, 16);
  if (end == ptr) {
    return std::nullopt;
  }
  ptr = end;
  if (*ptr != ':') {
    return std::nullopt;
  }
  ++ptr;
  strtoull(ptr, &end, 16);
  if (end == ptr) {
    return std::nullopt;
  }
  ptr = end;
  if (!SkipSpaces(&ptr)) {
    return std::nullopt;
  }

  // inode
  strtoull(ptr, &end, 10);
  if (end == ptr) {
    return std::nullopt;
  }
  ptr = end;
  if (*ptr != '\0' && !SkipSpaces(&ptr)) {
    return std::nullopt;
  }

  const uint8_t* str_start = reinterpret_cast<const uint8_t*>(ptr);
  size_t str_len = static_cast<size_t>(line.end().base() - ptr) - 1;
  size_t padding = base::AlignUp(str_len, 8) - str_len;

  const uint8_t* record_start = reinterpret_cast<const uint8_t*>(&record);

  size_t size = sizeof(mmap2_record) + str_len + padding;
  record.header.size = static_cast<uint16_t>(size);

  auto build_id = GetBuildId(std::string(ptr, str_len), record);
  if (build_id && build_id->size() <= mmap2_record::kMaxBuildIdSize) {
    memcpy(record.build_id_buf, build_id->data(), build_id->size());
    record.build_id_size = static_cast<uint8_t>(build_id->size());
  }

  std::vector<uint8_t> res;

  if (!is_executable) {
    return res;
  }

  res.reserve(sizeof(mmap2_record) + str_len + padding);
  res.insert(res.end(), record_start, record_start + sizeof(mmap2_record));
  res.insert(res.end(), str_start, str_start + str_len);
  res.resize(size, 0);

  return res;
}

base::StatusOr<std::vector<uint8_t>> ParseMappings(std::string content,
                                                   uint32_t pid) {
  std::vector<uint8_t> result;

  auto start = content.begin();
  while (true) {
    if (start == content.end()) {
      return result;
    }

    auto end = std::find(start, content.end(), '\n');

    if (end == content.end()) {
      return base::ErrStatus("Mapping line does not end in new line.");
    }
    ++end;

    std::optional<std::vector<uint8_t>> mapping =
        ParseLine(std::string(start, end), pid);
    if (!mapping) {
      return base::ErrStatus("Failed to parse line %s",
                             std::string(start, end).c_str());
    }
    result.insert(result.end(), mapping->begin(), mapping->end());
    start = end;
  }
}

}  // namespace

base::StatusOr<std::vector<uint8_t>> CollectMappings(uint32_t pid) {
  std::string content;
  std::string path = "/proc/" + std::to_string(pid) + "/maps";
  if (!base::ReadFile(path, &content)) {
    return base::ErrStatus("Failed to read %s", path.c_str());
  }

  return ParseMappings(std::move(content), pid);
}

}  // namespace perfetto::perf
