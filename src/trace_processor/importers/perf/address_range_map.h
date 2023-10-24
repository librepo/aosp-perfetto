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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_ADDRESS_RANGE_MAP_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_ADDRESS_RANGE_MAP_H_

#include <map>
#include <memory>
#include "local_perf_event.h"

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/trace_processor/status.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/perf/file_header.h"

namespace perfetto {
namespace trace_processor {
namespace perf_file {

struct AddressRange {
  uint64_t start;
  uint64_t end;
  bool Contains(uint64_t addr) const { return start <= addr && addr < end; }

  bool Contains(AddressRange other) const {
    return start <= other.start && other.end <= end;
  }

  bool Overlaps(AddressRange other) const {
    return start < other.end && other.start < end;
  }

  bool IsValid() const { return start < end; }
};

struct CompareAddressRange {
  using is_transparent = void;
  // Keeps ranges sorted by end address
  bool operator()(const AddressRange& lhs, const AddressRange& rhs) const {
    return lhs.end < rhs.end;
  }

  // Overload to implement PC lookup via upper_bound.
  bool operator()(const AddressRange& lhs, uint64_t pc) const {
    return lhs.end < pc;
  }

  // Overload to implement PC lookup via upper_bound.
  bool operator()(uint64_t pc, const AddressRange& rhs) const {
    return pc < rhs.end;
  }
};

template <typename Value>
class AddressRangeMap {
 public:
  // Returns true if overlaps where found
  bool RemoveOverlapsAndInsert(AddressRange range, Value mapping) {
    auto it = map_.upper_bound(range.start);
    PERFETTO_DCHECK(it == map_.end() || range.start < it->first.end);

    bool deleted = false;
    while (it != map_.end() && range.end > it->first.start) {
      deleted = true;
      it = map_.erase(it);
    }
    map_.emplace_hint(it, range, std::move(mapping));
    return deleted;
  }

  const Value* Find(uint64_t address) const {
    auto it = map_.upper_bound(address);

    if (it != map_.end() && it->first.Contains(address)) {
      return &it->second;
    }
    return nullptr;
  }

  Value* Find(uint64_t address) {
    auto it = map_.upper_bound(address);

    if (it != map_.end() && it->first.Contains(address)) {
      return &it->second;
    }
    return nullptr;
  }

 private:
  // Invariant: There are no overlapping ranges in the map. Which makes
  // lookups O(log N)
  std::map<AddressRange, Value, CompareAddressRange> map_;
};

}  // namespace perf_file
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_ADDRESS_RANGE_MAP_H_
