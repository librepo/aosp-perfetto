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

#include "perfetto/ext/trace_processor/importers/memory_tracker/raw_allocator_dump.h"

namespace perfetto {
namespace trace_processor {

const char RawAllocatorDump::kNameSize[] = "size";
const char RawAllocatorDump::kNameObjectCount[] = "object_count";
const char RawAllocatorDump::kTypeScalar[] = "scalar";
const char RawAllocatorDump::kTypeString[] = "string";
const char RawAllocatorDump::kUnitsBytes[] = "bytes";
const char RawAllocatorDump::kUnitsObjects[] = "objects";

RawAllocatorDump::AllocatorDumpEntry::AllocatorDumpEntry()
    : entry_type(kString), value_uint64() {}

RawAllocatorDump::AllocatorDumpEntry::AllocatorDumpEntry(std::string n,
                                                         std::string u,
                                                         uint64_t v)
    : name(n), units(u), entry_type(kUint64), value_uint64(v) {}

RawAllocatorDump::AllocatorDumpEntry::AllocatorDumpEntry(std::string n,
                                                         std::string u,
                                                         std::string v)
    : name(n), units(u), entry_type(kString), value_string(v) {}

RawAllocatorDump::AllocatorDumpEntry::AllocatorDumpEntry(
    AllocatorDumpEntry&& other) noexcept = default;

RawAllocatorDump::AllocatorDumpEntry&
RawAllocatorDump::AllocatorDumpEntry::operator=(AllocatorDumpEntry&& other) =
    default;

bool RawAllocatorDump::AllocatorDumpEntry::operator==(
    const AllocatorDumpEntry& rhs) const {
  if (!(name == rhs.name && units == rhs.units && entry_type == rhs.entry_type))
    return false;
  switch (entry_type) {
    case EntryType::kUint64:
      return value_uint64 == rhs.value_uint64;
    case EntryType::kString:
      return value_string == rhs.value_string;
  }
  return false;
}

RawAllocatorDump::RawAllocatorDump(std::string absolute_name,
                                   LevelOfDetail level,
                                   MemoryAllocatorDumpGuid guid)
    : absolute_name_(absolute_name),
      level_of_detail_(level),
      guid_(guid),
      weak_(false),
      flags_(Flags::DEFAULT) {}

void RawAllocatorDump::AddScalar(const char* name,
                                 const char* units,
                                 uint64_t value) {
  entries_.emplace_back(name, units, value);
}

void RawAllocatorDump::AddString(const char* name,
                                 const char* units,
                                 const std::string& value) {
  // String attributes are disabled in background mode.
  if (level_of_detail_ == LevelOfDetail::BACKGROUND) {
    return;
  }
  entries_.emplace_back(name, units, value);
}

}  //  namespace trace_processor
}  //  namespace perfetto
