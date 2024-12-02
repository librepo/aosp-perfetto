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

#include "src/trace_processor/importers/etm/virtual_address_space.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "src/trace_processor/importers/etm/mapping_version.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/perf_tables_py.h"
#include "src/trace_processor/tables/profiler_tables_py.h"

namespace perfetto::trace_processor::etm {
namespace {

// Mappings ordered by ascending address and descending creation time. We
// resolve collisions by additionally ordering by mapping_id. Note that if two
// mappings overlap, and they are created at the same time, only the one with
// the higher mapping_id will be used. (Although iun practice this should never
// happen, TM)
struct FullSort {
  bool operator()(const MappingVersion& lhs, const MappingVersion& rhs) const {
    if (lhs.start() < rhs.start()) {
      return true;
    }
    if (rhs.start() < lhs.start()) {
      return false;
    }
    if (lhs.create_ts() > rhs.create_ts()) {
      return true;
    }
    if (rhs.create_ts() > lhs.create_ts()) {
      return false;
    }
    return lhs.id() < rhs.id();
  }
};

using SortedMappingsWithOverlaps = std::set<MappingVersion, FullSort>;
using Vertices = std::set<uint64_t>;

// Sorts mappings and computes all the vertices.
std::pair<SortedMappingsWithOverlaps, Vertices> SortMappingsForUpid(
    const TraceStorage* storage,
    std::optional<UniquePid> upid) {
  const auto& mmap_table = storage->mmap_record_table();
  const auto& mapping_table = storage->stack_profile_mapping_table();
  Query q;
  q.constraints = {upid.has_value() ? mmap_table.upid().eq(*upid)
                                    : mmap_table.upid().is_null()};
  q.orders = {mmap_table.ts().ascending()};

  std::set<MappingVersion, FullSort> mappings;
  std::set<uint64_t> points;

  for (auto mmap = mmap_table.FilterToIterator(q); mmap; ++mmap) {
    const auto mapping = *mapping_table.FindById(mmap.mapping_id());
    if (static_cast<uint64_t>(mapping.start()) >=
        static_cast<uint64_t>(mapping.end())) {
      continue;
    }
    auto [it, success] = mappings.insert(MappingVersion(mmap.ts(), mapping));
    PERFETTO_CHECK(success);
    points.insert(it->start());
    points.insert(it->end());
  }
  return {std::move(mappings), std::move(points)};
}

}  // namespace

VirtualAddressSpace::VirtualAddressSpace(const TraceStorage* storage,
                                         std::optional<UniquePid> upid) {
  auto [mappings, vertices] = SortMappingsForUpid(storage, upid);

  // Go over the mappins and process each vertex.
  while (!mappings.empty()) {
    auto node = mappings.extract(mappings.begin());
    auto end = vertices.begin();
    // Mapping starts at the vertex, noting to do.
    while (*end <= node.value().start()) {
      end = vertices.erase(end);
    }
    // The mapping ends at this vertex, no need to split it.
    if (node.value().end() == *end) {
      mappings_.push_back(std::move(node.value()));
    }
    // The mapping ends at this vertex, no need to split it.
    else {
      mappings_.push_back(node.value().SplitFront(*end));
      mappings.insert(std::move(node));
    }
  }
}

const MappingVersion* VirtualAddressSpace::FindMapping(int64_t ts,
                                                       uint64_t address) const {
  if (address == std::numeric_limits<uint64_t>::max()) {
    return nullptr;
  }

  auto it = std::lower_bound(mappings_.begin(), mappings_.end(),
                             LookupKey{address, ts}, Lookup());

  if (it == mappings_.end() || address < it->start()) {
    return nullptr;
  }
  return &*it;
}

}  // namespace perfetto::trace_processor::etm
