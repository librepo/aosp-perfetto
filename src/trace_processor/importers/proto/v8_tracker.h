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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_TRACKER_H_

#include <cstddef>
#include <cstdint>

#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include "perfetto/ext/base/hash.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/trace_processor/trace_processor_storage.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/tables/v8_tables_py.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

// Helper class to keep track of v8 code so that we can correctly symbolize v8
// frames.
// This class keeps track of all the V8CodeLoad events for a given upid. It
// builds a range map from address ranges to v8_code instances for each process.
// If we need to symbolize a frame we can then just lookup the program counter
// associated with it in the range map and determine if this falls into the
// address range of a v8_code entry.

// V8 code can come and go, it is allocated on the v8 heap and it can be garbage
// collected when no longer used (or replaced with more optimized code). We do
// not get code unload events, so this tracker will remove v8_code blocks if a
// new block is added that overlaps with an existing one (effectively treating
// it as an unload event followed by the load event). This also means that the
// time the sample was takes matters for symbolization purposes as different
// code might be loaded at the same address at different times.
class V8Tracker {
 public:
  explicit V8Tracker(TraceProcessorContext* context);

  // Attention: ts must be => to the last one passed to either this function or
  // MaybeAddV8Frame. That is samples and V8CodeLoad events must be processed
  // ordered by time!
  void OnCodeLoad(int64_t ts, tables::V8CodeTable::RowReference v8_code);

  // If the passed in data corresponds to a v8 frame, it inserts a row for it in
  // the V8StackFrameTable table and returns its id. Returns nullptr if this is
  // not a v8 frame. Attention: ts must be => to the last one passed to either
  // this function or OnCodeLoad. That is samples and V8CodeLoad events must be
  // processed ordered by time!
  std::optional<tables::V8StackFrameTable::Id> MaybeAddV8Frame(
      int64_t ts,
      UniquePid upid,
      MappingId stack_frame_mapping_id,
      uint64_t rel_pc);

 private:
  template <class T>
  struct TableIdHash {
    std::size_t operator()(typename T::Id id) const {
      return std::hash<uint32_t>{}(id.value);
    }
  };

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

  // Keeps track of all the v8 code AddressRanges for a given process (i.e.
  // virtual memory address space).
  class CodeMap {
   public:
    void RemoveOverlapsAndInsert(int64_t ts,
                                 AddressRange range,
                                 tables::V8CodeTable::RowReference v8_code);
    std::optional<tables::V8CodeTable::RowReference> FindPc(uint64_t pc) const;

   private:
    // Invariant: There are no overlapping ranges in the map. Which makes
    // lookups O(log N)
    std::map<AddressRange,
             tables::V8CodeTable::RowReference,
             CompareAddressRange>
        ranges_;
  };

  void CheckEventTs(int64_t ts);

  uint64_t GetAbsolutePc(MappingId mapping_id, uint64_t rel_pc) const;
  StringId GetFunctionNameForFrame(
      tables::V8CodeTable::ConstRowReference v8_code);

  TraceProcessorContext& context_;
  std::map<UniquePid, CodeMap> processes_;

  int64_t last_seen_ts_{std::numeric_limits<int64_t>::min()};

  std::unordered_map<tables::V8StackFrameTable::Row,
                     tables::V8StackFrameTable::Id>
      stack_index_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_TRACKER_H_
