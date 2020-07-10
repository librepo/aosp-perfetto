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

#include "perfetto/ext/trace_processor/importers/memory_tracker/memory_allocator_node_guid.h"

#include <inttypes.h>

#include "perfetto/ext/base/string_utils.h"

namespace perfetto {
namespace trace_processor {

namespace {

uint64_t HashString(const std::string& str) {
  std::hash<std::string> hasher;
  uint64_t hash = static_cast<uint64_t>(hasher(str));
  return hash;
}

}  // namespace

MemoryAllocatorNodeGuid::MemoryAllocatorNodeGuid(uint64_t guid) : guid_(guid) {}

MemoryAllocatorNodeGuid::MemoryAllocatorNodeGuid()
    : MemoryAllocatorNodeGuid(0u) {}

MemoryAllocatorNodeGuid::MemoryAllocatorNodeGuid(const std::string& guid_str)
    : MemoryAllocatorNodeGuid(HashString(guid_str)) {}

std::string MemoryAllocatorNodeGuid::ToString() const {
  size_t max_size = 19;  // Max uint64 is 0xFFFFFFFFFFFFFFFF + 1 for null byte.
  std::string buf;
  buf.resize(max_size);
  auto final_size = snprintf(&buf[0], max_size, "%lx", guid_);
  PERFETTO_DCHECK(final_size >= 0);
  buf.resize(static_cast<size_t>(final_size));  // Cuts off the final null byte.
  return buf;
}

}  // namespace trace_processor
}  // namespace perfetto
