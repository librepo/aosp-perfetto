/*
 * Copyright (C) 2017 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_TRACE_STORAGE_H_
#define SRC_TRACE_PROCESSOR_TRACE_STORAGE_H_

#include <array>
#include <deque>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/hash.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/ext/base/time.h"
#include "perfetto/ext/base/utils.h"
#include "src/trace_processor/bit_vector.h"
#include "src/trace_processor/ftrace_utils.h"
#include "src/trace_processor/metadata.h"
#include "src/trace_processor/stats.h"
#include "src/trace_processor/string_pool.h"
#include "src/trace_processor/variadic.h"

namespace perfetto {
namespace trace_processor {

// UniquePid is an offset into |unique_processes_|. This is necessary because
// Unix pids are reused and thus not guaranteed to be unique over a long
// period of time.
using UniquePid = uint32_t;

// UniqueTid is an offset into |unique_threads_|. Necessary because tids can
// be reused.
using UniqueTid = uint32_t;

// StringId is an offset into |string_pool_|.
using StringId = StringPool::Id;

// Identifiers for all the tables in the database.
enum TableId : uint8_t {
  // Intentionally don't have TableId == 0 so that RowId == 0 can refer to an
  // invalid row id.
  kCounterValues = 1,
  kRawEvents = 2,
  kInstants = 3,
  kSched = 4,
  kNestableSlices = 5,
};

// The top 8 bits are set to the TableId and the bottom 32 to the row of the
// table.
using RowId = int64_t;
static const RowId kInvalidRowId = 0;

using ArgSetId = uint32_t;
static const ArgSetId kInvalidArgSetId = 0;

enum RefType {
  kRefNoRef = 0,
  kRefUtid = 1,
  kRefCpuId = 2,
  kRefIrq = 3,
  kRefSoftIrq = 4,
  kRefUpid = 5,
  kRefGpuId = 6,
  kRefGlobalAsyncTrack = 7,
  kRefProcessAsyncTrack = 8,
  kRefMax
};

const std::vector<const char*>& GetRefTypeStringMap();

// Represents a column of numeric data in the storage.
template <typename T>
class NumericColumn {
 public:
  NumericColumn(bool sorted = false) : sorted_(sorted) {}

  NumericColumn(NumericColumn&&) noexcept = default;
  NumericColumn& operator=(NumericColumn&&) = default;

  // Returns the value at index |idx| or null if the value is unknown.
  base::Optional<T> Get(uint32_t idx) const {
    PERFETTO_DCHECK(idx < Size());
    return valid_.IsSet(idx) ? base::make_optional(data_[idx]) : base::nullopt;
  }

  // Adds the value given by |val| to the end of the column of data.
  void Append(T val) {
    data_.emplace_back(val);
    valid_.Append(true);
  }

  // Adds the "null" value to the end of the column of data.
  void AppendNull() {
    data_.emplace_back(T{});
    valid_.Append(false);
  }

  // Sets the value at |idx| to |val| clearing the null state of this index
  // if the value was null.
  void Set(uint32_t idx, T val) {
    PERFETTO_DCHECK(idx < Size());
    data_[idx] = val;
    valid_.Set(idx, true);
  }

  // Returns the lower bound index of |val| for the sorted numeric column.
  // Note: this method requires |IsSorted()| == true.
  uint32_t LowerBound(T val) const {
    PERFETTO_DCHECK(IsSorted());
    auto it = std::lower_bound(data_.begin(), data_.end(), val);
    return static_cast<uint32_t>(std::distance(data_.begin(), it));
  }

  // Returns the upper bound index of |val| for the sorted numeric column.
  // Note: this method requires |IsSorted()| == true.
  uint32_t UpperBound(T val) const {
    PERFETTO_DCHECK(IsSorted());
    auto it = std::upper_bound(data_.begin(), data_.end(), val);
    return static_cast<uint32_t>(std::distance(data_.begin(), it));
  }

  // Returns the index of |val| at the start index given by |start| or |Size()|
  // if |val| is not present.
  uint32_t Find(T val, uint32_t start) const {
    auto it = std::find(data_.begin() + start, data_.end(), val);
    return static_cast<uint32_t>(std::distance(data_.begin(), it));
  }

  // Returns whether this column is sorted.
  bool IsSorted() const { return sorted_; }

  // Returns the size of the column.
  uint32_t Size() const { return valid_.Size(); }

 private:
  NumericColumn(const NumericColumn&) = delete;
  NumericColumn& operator=(const NumericColumn&) = delete;

  bool sorted_ = false;

  std::deque<T> data_;
  BitVector valid_;
};

// Stores a data inside a trace file in a columnar form. This makes it efficient
// to read or search across a single field of the trace (e.g. all the thread
// names for a given CPU).
class TraceStorage {
 public:
  TraceStorage();

  virtual ~TraceStorage();

  // Information about a unique process seen in a trace.
  struct Process {
    explicit Process(uint32_t p) : pid(p) {}
    int64_t start_ns = 0;
    StringId name_id = 0;
    uint32_t pid = 0;
    base::Optional<UniquePid> pupid;
  };

  // Information about a unique thread seen in a trace.
  struct Thread {
    explicit Thread(uint32_t t) : tid(t) {}
    int64_t start_ns = 0;
    int64_t end_ns = 0;
    StringId name_id = 0;
    base::Optional<UniquePid> upid;
    uint32_t tid = 0;
  };

  // Generic key value storage which can be referenced by other tables.
  class Args {
   public:
    struct Arg {
      StringId flat_key = 0;
      StringId key = 0;
      Variadic value = Variadic::Integer(0);

      // This is only used by the arg tracker and so is not part of the hash.
      RowId row_id = 0;
    };

    struct ArgHasher {
      uint64_t operator()(const Arg& arg) const noexcept {
        base::Hash hash;
        hash.Update(arg.key);
        // We don't hash arg.flat_key because it's a subsequence of arg.key.
        switch (arg.value.type) {
          case Variadic::Type::kInt:
            hash.Update(arg.value.int_value);
            break;
          case Variadic::Type::kUint:
            hash.Update(arg.value.uint_value);
            break;
          case Variadic::Type::kString:
            hash.Update(arg.value.string_value);
            break;
          case Variadic::Type::kReal:
            hash.Update(arg.value.real_value);
            break;
          case Variadic::Type::kPointer:
            hash.Update(arg.value.pointer_value);
            break;
          case Variadic::Type::kBool:
            hash.Update(arg.value.bool_value);
            break;
          case Variadic::Type::kJson:
            hash.Update(arg.value.json_value);
            break;
        }
        return hash.digest();
      }
    };

    Args() : set_ids_(true) {}

    const NumericColumn<ArgSetId>& set_ids() const { return set_ids_; }
    const std::deque<StringId>& flat_keys() const { return flat_keys_; }
    const std::deque<StringId>& keys() const { return keys_; }
    const std::deque<Variadic>& arg_values() const { return arg_values_; }
    uint32_t args_count() const { return set_ids_.Size(); }

    ArgSetId AddArgSet(const std::vector<Arg>& args,
                       uint32_t begin,
                       uint32_t end) {
      base::Hash hash;
      for (uint32_t i = begin; i < end; i++) {
        hash.Update(ArgHasher()(args[i]));
      }

      ArgSetHash digest = hash.digest();
      auto it = arg_row_for_hash_.find(digest);
      if (it != arg_row_for_hash_.end()) {
        return set_ids_.Get(it->second).value();
      }

      // The +1 ensures that nothing has an id == kInvalidArgSetId == 0.
      ArgSetId id = static_cast<uint32_t>(arg_row_for_hash_.size()) + 1;
      arg_row_for_hash_.emplace(digest, args_count());
      for (uint32_t i = begin; i < end; i++) {
        const auto& arg = args[i];
        set_ids_.Append(id);
        flat_keys_.emplace_back(arg.flat_key);
        keys_.emplace_back(arg.key);
        arg_values_.emplace_back(arg.value);
      }
      return id;
    }

   private:
    using ArgSetHash = uint64_t;

    NumericColumn<ArgSetId> set_ids_;
    std::deque<StringId> flat_keys_;
    std::deque<StringId> keys_;
    std::deque<Variadic> arg_values_;

    std::unordered_map<ArgSetHash, uint32_t> arg_row_for_hash_;
  };

  class Slices {
   public:
    Slices() : start_ns_(true) {}

    inline uint32_t AddSlice(uint32_t cpu,
                             int64_t start_ns,
                             int64_t duration_ns,
                             UniqueTid utid,
                             ftrace_utils::TaskState end_state,
                             int32_t priority) {
      cpus_.Append(cpu);
      start_ns_.Append(start_ns);
      durations_.Append(duration_ns);
      utids_.Append(utid);
      end_states_.emplace_back(end_state);
      priorities_.Append(priority);

      if (utid >= rows_for_utids_.size())
        rows_for_utids_.resize(utid + 1);
      rows_for_utids_[utid].emplace_back(slice_count() - 1);
      return slice_count() - 1;
    }

    void set_duration(uint32_t index, int64_t duration_ns) {
      durations_.Set(index, duration_ns);
    }

    void set_end_state(uint32_t index, ftrace_utils::TaskState end_state) {
      end_states_[index] = end_state;
    }

    uint32_t slice_count() const { return start_ns_.Size(); }

    const NumericColumn<uint32_t>& cpus() const { return cpus_; }

    const NumericColumn<int64_t>& start_ns() const { return start_ns_; }

    const NumericColumn<int64_t>& durations() const { return durations_; }

    const NumericColumn<UniqueTid>& utids() const { return utids_; }

    const std::deque<ftrace_utils::TaskState>& end_state() const {
      return end_states_;
    }

    const NumericColumn<int32_t>& priorities() const { return priorities_; }

    const std::deque<std::vector<uint32_t>>& rows_for_utids() const {
      return rows_for_utids_;
    }

   private:
    // Each deque below has the same number of entries (the number of slices
    // in the trace for the CPU).
    NumericColumn<uint32_t> cpus_;
    NumericColumn<int64_t> start_ns_;
    NumericColumn<int64_t> durations_;
    NumericColumn<UniqueTid> utids_;
    std::deque<ftrace_utils::TaskState> end_states_;
    NumericColumn<int32_t> priorities_;

    // One row per utid.
    std::deque<std::vector<uint32_t>> rows_for_utids_;
  };

  class NestableSlices {
   public:
    NestableSlices() : start_ns_(true) {}

    inline uint32_t AddSlice(int64_t start_ns,
                             int64_t duration_ns,
                             int64_t ref,
                             RefType type,
                             StringId cat,
                             StringId name,
                             uint8_t depth,
                             int64_t stack_id,
                             int64_t parent_stack_id) {
      start_ns_.Append(start_ns);
      durations_.Append(duration_ns);
      refs_.Append(ref);
      types_.emplace_back(type);
      cats_.emplace_back(cat);
      names_.emplace_back(name);
      depths_.Append(depth);
      stack_ids_.Append(stack_id);
      parent_stack_ids_.Append(parent_stack_id);
      arg_set_ids_.Append(kInvalidArgSetId);
      return slice_count() - 1;
    }

    void set_duration(uint32_t index, int64_t duration_ns) {
      durations_.Set(index, duration_ns);
    }

    void set_stack_id(uint32_t index, int64_t stack_id) {
      stack_ids_.Set(index, stack_id);
    }

    void set_arg_set_id(uint32_t index, ArgSetId id) {
      arg_set_ids_.Set(index, id);
    }

    uint32_t slice_count() const { return start_ns_.Size(); }

    const NumericColumn<int64_t>& start_ns() const { return start_ns_; }
    const NumericColumn<int64_t>& durations() const { return durations_; }
    const NumericColumn<int64_t>& refs() const { return refs_; }
    const std::deque<RefType>& types() const { return types_; }
    const std::deque<StringId>& cats() const { return cats_; }
    const std::deque<StringId>& names() const { return names_; }
    const NumericColumn<uint8_t>& depths() const { return depths_; }
    const NumericColumn<int64_t>& stack_ids() const { return stack_ids_; }
    const NumericColumn<int64_t>& parent_stack_ids() const {
      return parent_stack_ids_;
    }
    const NumericColumn<ArgSetId>& arg_set_ids() const { return arg_set_ids_; }

   private:
    NumericColumn<int64_t> start_ns_;
    NumericColumn<int64_t> durations_;
    NumericColumn<int64_t> refs_;
    std::deque<RefType> types_;
    // TODO(eseckler): Remove this column and store the category in the args
    // table instead, similar to what we do for instant events.
    std::deque<StringId> cats_;
    std::deque<StringId> names_;
    NumericColumn<uint8_t> depths_;
    NumericColumn<int64_t> stack_ids_;
    NumericColumn<int64_t> parent_stack_ids_;
    NumericColumn<ArgSetId> arg_set_ids_;
  };

  class CounterDefinitions {
   public:
    using Id = uint32_t;
    static constexpr Id kInvalidId = std::numeric_limits<Id>::max();

    inline Id AddCounterDefinition(StringId name_id,
                                   int64_t ref,
                                   RefType type) {
      base::Hash hash;
      hash.Update(name_id);
      hash.Update(ref);
      hash.Update(type);

      // TODO(lalitm): this is a perf bottleneck and likely we can do something
      // quite a bit better here.
      uint64_t digest = hash.digest();
      auto it = hash_to_row_idx_.find(digest);
      if (it != hash_to_row_idx_.end())
        return it->second;

      name_ids_.emplace_back(name_id);
      refs_.Append(ref);
      types_.emplace_back(type);
      hash_to_row_idx_.emplace(digest, size() - 1);
      return size() - 1;
    }

    uint32_t size() const { return static_cast<uint32_t>(name_ids_.size()); }

    const std::deque<StringId>& name_ids() const { return name_ids_; }

    const NumericColumn<int64_t>& refs() const { return refs_; }

    const std::deque<RefType>& types() const { return types_; }

   private:
    std::deque<StringId> name_ids_;
    NumericColumn<int64_t> refs_;
    std::deque<RefType> types_;

    std::unordered_map<uint64_t, uint32_t> hash_to_row_idx_;
  };

  class CounterValues {
   public:
    inline uint32_t AddCounterValue(CounterDefinitions::Id counter_id,
                                    int64_t timestamp,
                                    double value) {
      counter_ids_.Append(counter_id);
      timestamps_.Append(timestamp);
      values_.Append(value);
      arg_set_ids_.Append(kInvalidArgSetId);

      if (counter_id != CounterDefinitions::kInvalidId) {
        if (counter_id >= rows_for_counter_id_.size()) {
          rows_for_counter_id_.resize(counter_id + 1);
        }
        rows_for_counter_id_[counter_id].emplace_back(size() - 1);
      }
      return size() - 1;
    }

    void set_counter_id(uint32_t index, CounterDefinitions::Id counter_id) {
      PERFETTO_DCHECK(counter_ids_.Get(index).value() ==
                      CounterDefinitions::kInvalidId);

      counter_ids_.Set(index, counter_id);
      if (counter_id >= rows_for_counter_id_.size()) {
        rows_for_counter_id_.resize(counter_id + 1);
      }

      auto* new_rows = &rows_for_counter_id_[counter_id];
      new_rows->insert(
          std::upper_bound(new_rows->begin(), new_rows->end(), index), index);
    }

    void set_arg_set_id(uint32_t row, ArgSetId id) {
      arg_set_ids_.Set(row, id);
    }

    uint32_t size() const { return counter_ids_.Size(); }

    const NumericColumn<CounterDefinitions::Id>& counter_ids() const {
      return counter_ids_;
    }

    const NumericColumn<int64_t>& timestamps() const { return timestamps_; }

    const NumericColumn<double>& values() const { return values_; }

    const NumericColumn<ArgSetId>& arg_set_ids() const { return arg_set_ids_; }

    const std::deque<std::vector<uint32_t>>& rows_for_counter_id() const {
      return rows_for_counter_id_;
    }

   private:
    NumericColumn<CounterDefinitions::Id> counter_ids_;
    NumericColumn<int64_t> timestamps_;
    NumericColumn<double> values_;
    NumericColumn<ArgSetId> arg_set_ids_;

    // Indexed by counter_id value and contains the row numbers corresponding to
    // it.
    std::deque<std::vector<uint32_t>> rows_for_counter_id_;
  };

  class SqlStats {
   public:
    static constexpr size_t kMaxLogEntries = 100;
    uint32_t RecordQueryBegin(const std::string& query,
                              int64_t time_queued,
                              int64_t time_started);
    void RecordQueryFirstNext(uint32_t row, int64_t time_first_next);
    void RecordQueryEnd(uint32_t row, int64_t time_end);
    size_t size() const { return queries_.size(); }
    const std::deque<std::string>& queries() const { return queries_; }
    const std::deque<int64_t>& times_queued() const { return times_queued_; }
    const std::deque<int64_t>& times_started() const { return times_started_; }
    const std::deque<int64_t>& times_first_next() const {
      return times_first_next_;
    }
    const std::deque<int64_t>& times_ended() const { return times_ended_; }

   private:
    uint32_t popped_queries_ = 0;

    std::deque<std::string> queries_;
    std::deque<int64_t> times_queued_;
    std::deque<int64_t> times_started_;
    std::deque<int64_t> times_first_next_;
    std::deque<int64_t> times_ended_;
  };

  class Instants {
   public:
    inline uint32_t AddInstantEvent(int64_t timestamp,
                                    StringId name_id,
                                    double value,
                                    int64_t ref,
                                    RefType type) {
      timestamps_.Append(timestamp);
      name_ids_.emplace_back(name_id);
      values_.Append(value);
      refs_.Append(ref);
      types_.emplace_back(type);
      arg_set_ids_.Append(kInvalidArgSetId);
      return instant_count() - 1;
    }

    void set_ref(uint32_t row, int64_t ref) { refs_.Set(row, ref); }

    void set_arg_set_id(uint32_t row, ArgSetId id) {
      arg_set_ids_.Set(row, id);
    }

    uint32_t instant_count() const { return timestamps_.Size(); }

    const NumericColumn<int64_t>& timestamps() const { return timestamps_; }

    const std::deque<StringId>& name_ids() const { return name_ids_; }

    const NumericColumn<double>& values() const { return values_; }

    const NumericColumn<int64_t>& refs() const { return refs_; }

    const std::deque<RefType>& types() const { return types_; }

    const NumericColumn<ArgSetId>& arg_set_ids() const { return arg_set_ids_; }

   private:
    NumericColumn<int64_t> timestamps_;
    std::deque<StringId> name_ids_;
    NumericColumn<double> values_;
    NumericColumn<int64_t> refs_;
    std::deque<RefType> types_;
    NumericColumn<ArgSetId> arg_set_ids_;
  };

  class RawEvents {
   public:
    inline RowId AddRawEvent(int64_t timestamp,
                             StringId name_id,
                             uint32_t cpu,
                             UniqueTid utid) {
      timestamps_.Append(timestamp);
      name_ids_.emplace_back(name_id);
      cpus_.Append(cpu);
      utids_.Append(utid);
      arg_set_ids_.Append(kInvalidArgSetId);
      return CreateRowId(TableId::kRawEvents, raw_event_count() - 1);
    }

    void set_arg_set_id(uint32_t row, ArgSetId id) {
      arg_set_ids_.Set(row, id);
    }

    uint32_t raw_event_count() const { return timestamps_.Size(); }

    const NumericColumn<int64_t>& timestamps() const { return timestamps_; }

    const std::deque<StringId>& name_ids() const { return name_ids_; }

    const NumericColumn<uint32_t>& cpus() const { return cpus_; }

    const NumericColumn<UniqueTid>& utids() const { return utids_; }

    const NumericColumn<ArgSetId>& arg_set_ids() const { return arg_set_ids_; }

   private:
    NumericColumn<int64_t> timestamps_;
    std::deque<StringId> name_ids_;
    NumericColumn<uint32_t> cpus_;
    NumericColumn<UniqueTid> utids_;
    NumericColumn<ArgSetId> arg_set_ids_;
  };

  class AndroidLogs {
   public:
    inline size_t AddLogEvent(int64_t timestamp,
                              UniqueTid utid,
                              uint8_t prio,
                              StringId tag_id,
                              StringId msg_id) {
      timestamps_.Append(timestamp);
      utids_.Append(utid);
      prios_.Append(prio);
      tag_ids_.emplace_back(tag_id);
      msg_ids_.emplace_back(msg_id);
      return size() - 1;
    }

    uint32_t size() const { return timestamps_.Size(); }

    const NumericColumn<int64_t>& timestamps() const { return timestamps_; }
    const NumericColumn<UniqueTid>& utids() const { return utids_; }
    const NumericColumn<uint8_t>& prios() const { return prios_; }
    const std::deque<StringId>& tag_ids() const { return tag_ids_; }
    const std::deque<StringId>& msg_ids() const { return msg_ids_; }

   private:
    NumericColumn<int64_t> timestamps_;
    NumericColumn<UniqueTid> utids_;
    NumericColumn<uint8_t> prios_;
    std::deque<StringId> tag_ids_;
    std::deque<StringId> msg_ids_;
  };

  struct Stats {
    using IndexMap = std::map<int, int64_t>;
    int64_t value = 0;
    IndexMap indexed_values;
  };
  using StatsMap = std::array<Stats, stats::kNumKeys>;

  using MetadataMap = std::array<std::vector<Variadic>, metadata::kNumKeys>;

  class HeapProfileFrames {
   public:
    struct Row {
      StringId name_id;
      int64_t mapping_row;
      int64_t rel_pc;

      bool operator==(const Row& other) const {
        return std::tie(name_id, mapping_row, rel_pc) ==
               std::tie(other.name_id, other.mapping_row, other.rel_pc);
      }
    };

    uint32_t size() const { return static_cast<uint32_t>(names_.size()); }

    int64_t Insert(const Row& row) {
      names_.emplace_back(row.name_id);
      mappings_.Append(row.mapping_row);
      rel_pcs_.Append(row.rel_pc);
      return static_cast<int64_t>(names_.size()) - 1;
    }

    const std::deque<StringId>& names() const { return names_; }
    const NumericColumn<int64_t>& mappings() const { return mappings_; }
    const NumericColumn<int64_t>& rel_pcs() const { return rel_pcs_; }

   private:
    std::deque<StringId> names_;
    NumericColumn<int64_t> mappings_;
    NumericColumn<int64_t> rel_pcs_;
  };

  class HeapProfileCallsites {
   public:
    struct Row {
      int64_t depth;
      int64_t parent_id;
      int64_t frame_row;

      bool operator==(const Row& other) const {
        return std::tie(depth, parent_id, frame_row) ==
               std::tie(other.depth, other.parent_id, other.frame_row);
      }
    };

    uint32_t size() const { return frame_ids_.Size(); }

    int64_t Insert(const Row& row) {
      frame_depths_.Append(row.depth);
      parent_callsite_ids_.Append(row.parent_id);
      frame_ids_.Append(row.frame_row);
      return frame_depths_.Size() - 1;
    }

    const NumericColumn<int64_t>& frame_depths() const { return frame_depths_; }
    const NumericColumn<int64_t>& parent_callsite_ids() const {
      return parent_callsite_ids_;
    }
    const NumericColumn<int64_t>& frame_ids() const { return frame_ids_; }

   private:
    NumericColumn<int64_t> frame_depths_;
    NumericColumn<int64_t> parent_callsite_ids_;
    NumericColumn<int64_t> frame_ids_;
  };

  class HeapProfileMappings {
   public:
    struct Row {
      StringId build_id;
      int64_t offset;
      int64_t start;
      int64_t end;
      int64_t load_bias;
      StringId name_id;

      bool operator==(const Row& other) const {
        return std::tie(build_id, offset, start, end, load_bias, name_id) ==
               std::tie(other.build_id, other.offset, other.start, other.end,
                        other.load_bias, other.name_id);
      }
    };

    uint32_t size() const { return static_cast<uint32_t>(names_.size()); }

    int64_t Insert(const Row& row) {
      build_ids_.emplace_back(row.build_id);
      offsets_.Append(row.offset);
      starts_.Append(row.start);
      ends_.Append(row.end);
      load_biases_.Append(row.load_bias);
      names_.emplace_back(row.name_id);
      return static_cast<int64_t>(build_ids_.size()) - 1;
    }

    const std::deque<StringId>& build_ids() const { return build_ids_; }
    const NumericColumn<int64_t>& offsets() const { return offsets_; }
    const NumericColumn<int64_t>& starts() const { return starts_; }
    const NumericColumn<int64_t>& ends() const { return ends_; }
    const NumericColumn<int64_t>& load_biases() const { return load_biases_; }
    const std::deque<StringId>& names() const { return names_; }

   private:
    std::deque<StringId> build_ids_;
    NumericColumn<int64_t> offsets_;
    NumericColumn<int64_t> starts_;
    NumericColumn<int64_t> ends_;
    NumericColumn<int64_t> load_biases_;
    std::deque<StringId> names_;
  };

  class HeapProfileAllocations {
   public:
    struct Row {
      int64_t timestamp;
      UniquePid upid;
      int64_t callsite_id;
      int64_t count;
      int64_t size;
    };

    uint32_t size() const { return timestamps_.Size(); }

    void Insert(const Row& row) {
      timestamps_.Append(row.timestamp);
      upids_.Append(row.upid);
      callsite_ids_.Append(row.callsite_id);
      counts_.Append(row.count);
      sizes_.Append(row.size);
    }

    const NumericColumn<int64_t>& timestamps() const { return timestamps_; }
    const NumericColumn<UniquePid>& upids() const { return upids_; }
    const NumericColumn<int64_t>& callsite_ids() const { return callsite_ids_; }
    const NumericColumn<int64_t>& counts() const { return counts_; }
    const NumericColumn<int64_t>& sizes() const { return sizes_; }

   private:
    NumericColumn<int64_t> timestamps_;
    NumericColumn<UniquePid> upids_;
    NumericColumn<int64_t> callsite_ids_;
    NumericColumn<int64_t> counts_;
    NumericColumn<int64_t> sizes_;
  };

  void ResetStorage();

  UniqueTid AddEmptyThread(uint32_t tid) {
    unique_threads_.emplace_back(tid);
    return static_cast<UniqueTid>(unique_threads_.size() - 1);
  }

  UniquePid AddEmptyProcess(uint32_t pid) {
    unique_processes_.emplace_back(pid);
    return static_cast<UniquePid>(unique_processes_.size() - 1);
  }

  // Return an unqiue identifier for the contents of each string.
  // The string is copied internally and can be destroyed after this called.
  // Virtual for testing.
  virtual StringId InternString(base::StringView str) {
    return string_pool_.InternString(str);
  }

  Process* GetMutableProcess(UniquePid upid) {
    PERFETTO_DCHECK(upid < unique_processes_.size());
    return &unique_processes_[upid];
  }

  Thread* GetMutableThread(UniqueTid utid) {
    PERFETTO_DCHECK(utid < unique_threads_.size());
    return &unique_threads_[utid];
  }

  // Example usage: SetStats(stats::android_log_num_failed, 42);
  void SetStats(size_t key, int64_t value) {
    PERFETTO_DCHECK(key < stats::kNumKeys);
    PERFETTO_DCHECK(stats::kTypes[key] == stats::kSingle);
    stats_[key].value = value;
  }

  // Example usage: IncrementStats(stats::android_log_num_failed, -1);
  void IncrementStats(size_t key, int64_t increment = 1) {
    PERFETTO_DCHECK(key < stats::kNumKeys);
    PERFETTO_DCHECK(stats::kTypes[key] == stats::kSingle);
    stats_[key].value += increment;
  }

  // Example usage: IncrementIndexedStats(stats::cpu_failure, 1);
  void IncrementIndexedStats(size_t key, int index, int64_t increment = 1) {
    PERFETTO_DCHECK(key < stats::kNumKeys);
    PERFETTO_DCHECK(stats::kTypes[key] == stats::kIndexed);
    stats_[key].indexed_values[index] += increment;
  }

  // Example usage: SetIndexedStats(stats::cpu_failure, 1, 42);
  void SetIndexedStats(size_t key, int index, int64_t value) {
    PERFETTO_DCHECK(key < stats::kNumKeys);
    PERFETTO_DCHECK(stats::kTypes[key] == stats::kIndexed);
    stats_[key].indexed_values[index] = value;
  }

  // Example usage:
  // SetMetadata(metadata::benchmark_name,
  //             Variadic::String(storage->InternString("foo"));
  // Virtual for testing.
  virtual void SetMetadata(size_t key, Variadic value) {
    PERFETTO_DCHECK(key < metadata::kNumKeys);
    PERFETTO_DCHECK(metadata::kKeyTypes[key] == metadata::kSingle);
    PERFETTO_DCHECK(value.type == metadata::kValueTypes[key]);
    metadata_[key] = {value};
  }

  // Example usage:
  // AppendMetadata(metadata::benchmark_story_tags,
  //                Variadic::String(storage->InternString("bar"));
  // Virtual for testing.
  virtual void AppendMetadata(size_t key, Variadic value) {
    PERFETTO_DCHECK(key < metadata::kNumKeys);
    PERFETTO_DCHECK(metadata::kKeyTypes[key] == metadata::kMulti);
    PERFETTO_DCHECK(value.type == metadata::kValueTypes[key]);
    metadata_[key].push_back(value);
  }

  class ScopedStatsTracer {
   public:
    ScopedStatsTracer(TraceStorage* storage, size_t key)
        : storage_(storage), key_(key), start_ns_(base::GetWallTimeNs()) {}

    ~ScopedStatsTracer() {
      if (!storage_)
        return;
      auto delta_ns = base::GetWallTimeNs() - start_ns_;
      storage_->IncrementStats(key_, delta_ns.count());
    }

    ScopedStatsTracer(ScopedStatsTracer&& other) noexcept { MoveImpl(&other); }

    ScopedStatsTracer& operator=(ScopedStatsTracer&& other) {
      MoveImpl(&other);
      return *this;
    }

   private:
    ScopedStatsTracer(const ScopedStatsTracer&) = delete;
    ScopedStatsTracer& operator=(const ScopedStatsTracer&) = delete;

    void MoveImpl(ScopedStatsTracer* other) {
      storage_ = other->storage_;
      key_ = other->key_;
      start_ns_ = other->start_ns_;
      other->storage_ = nullptr;
    }

    TraceStorage* storage_;
    size_t key_;
    base::TimeNanos start_ns_;
  };

  ScopedStatsTracer TraceExecutionTimeIntoStats(size_t key) {
    return ScopedStatsTracer(this, key);
  }

  // Reading methods.
  // Virtual for testing.
  virtual NullTermStringView GetString(StringId id) const {
    return string_pool_.Get(id);
  }

  const Process& GetProcess(UniquePid upid) const {
    PERFETTO_DCHECK(upid < unique_processes_.size());
    return unique_processes_[upid];
  }

  const Thread& GetThread(UniqueTid utid) const {
    // Allow utid == 0 for idle thread retrieval.
    PERFETTO_DCHECK(utid < unique_threads_.size());
    return unique_threads_[utid];
  }

  static RowId CreateRowId(TableId table, uint32_t row) {
    return (static_cast<RowId>(table) << kRowIdTableShift) | row;
  }

  static std::pair<int8_t /*table*/, uint32_t /*row*/> ParseRowId(RowId rowid) {
    auto id = static_cast<uint64_t>(rowid);
    auto table_id = static_cast<uint8_t>(id >> kRowIdTableShift);
    auto row = static_cast<uint32_t>(id & ((1ull << kRowIdTableShift) - 1));
    return std::make_pair(table_id, row);
  }

  const Slices& slices() const { return slices_; }
  Slices* mutable_slices() { return &slices_; }

  const NestableSlices& nestable_slices() const { return nestable_slices_; }
  NestableSlices* mutable_nestable_slices() { return &nestable_slices_; }

  const CounterDefinitions& counter_definitions() const {
    return counter_definitions_;
  }
  CounterDefinitions* mutable_counter_definitions() {
    return &counter_definitions_;
  }

  const CounterValues& counter_values() const { return counter_values_; }
  CounterValues* mutable_counter_values() { return &counter_values_; }

  const SqlStats& sql_stats() const { return sql_stats_; }
  SqlStats* mutable_sql_stats() { return &sql_stats_; }

  const Instants& instants() const { return instants_; }
  Instants* mutable_instants() { return &instants_; }

  const AndroidLogs& android_logs() const { return android_log_; }
  AndroidLogs* mutable_android_log() { return &android_log_; }

  const StatsMap& stats() const { return stats_; }

  const MetadataMap& metadata() const { return metadata_; }

  const Args& args() const { return args_; }
  Args* mutable_args() { return &args_; }

  const RawEvents& raw_events() const { return raw_events_; }
  RawEvents* mutable_raw_events() { return &raw_events_; }

  const HeapProfileMappings& heap_profile_mappings() const {
    return heap_profile_mappings_;
  }
  HeapProfileMappings* mutable_heap_profile_mappings() {
    return &heap_profile_mappings_;
  }

  const HeapProfileFrames& heap_profile_frames() const {
    return heap_profile_frames_;
  }
  HeapProfileFrames* mutable_heap_profile_frames() {
    return &heap_profile_frames_;
  }

  const HeapProfileCallsites& heap_profile_callsites() const {
    return heap_profile_callsites_;
  }
  HeapProfileCallsites* mutable_heap_profile_callsites() {
    return &heap_profile_callsites_;
  }

  const HeapProfileAllocations& heap_profile_allocations() const {
    return heap_profile_allocations_;
  }
  HeapProfileAllocations* mutable_heap_profile_allocations() {
    return &heap_profile_allocations_;
  }

  const StringPool& string_pool() const { return string_pool_; }

  // |unique_processes_| always contains at least 1 element becuase the 0th ID
  // is reserved to indicate an invalid process.
  size_t process_count() const { return unique_processes_.size(); }

  // |unique_threads_| always contains at least 1 element becuase the 0th ID
  // is reserved to indicate an invalid thread.
  size_t thread_count() const { return unique_threads_.size(); }

  // Number of interned strings in the pool. Includes the empty string w/ ID=0.
  size_t string_count() const { return string_pool_.size(); }

  // Start / end ts (in nanoseconds) across the parsed trace events.
  // Returns (0, 0) if the trace is empty.
  std::pair<int64_t, int64_t> GetTraceTimestampBoundsNs() const;

 private:
  static constexpr uint8_t kRowIdTableShift = 32;

  using StringHash = uint64_t;

  TraceStorage(const TraceStorage&) = delete;
  TraceStorage& operator=(const TraceStorage&) = delete;

  TraceStorage(TraceStorage&&) = default;
  TraceStorage& operator=(TraceStorage&&) = default;

  // Stats about parsing the trace.
  StatsMap stats_{};

  // Trace metadata from chrome and benchmarking infrastructure.
  MetadataMap metadata_{};

  // One entry for each CPU in the trace.
  Slices slices_;

  // Args for all other tables.
  Args args_;

  // One entry for each unique string in the trace.
  StringPool string_pool_;

  // One entry for each UniquePid, with UniquePid as the index.
  // Never hold on to pointers to Process, as vector resize will
  // invalidate them.
  std::vector<Process> unique_processes_;

  // One entry for each UniqueTid, with UniqueTid as the index.
  std::deque<Thread> unique_threads_;

  // Slices coming from userspace events (e.g. Chromium TRACE_EVENT macros).
  NestableSlices nestable_slices_;

  // The type of counters in the trace. Can be thought of as the "metadata".
  CounterDefinitions counter_definitions_;

  // The values from the Counter events from the trace. This includes CPU
  // frequency events as well systrace trace_marker counter events.
  CounterValues counter_values_;

  SqlStats sql_stats_;

  // These are instantaneous events in the trace. They have no duration
  // and do not have a value that make sense to track over time.
  // e.g. signal events
  Instants instants_;

  // Raw events are every ftrace event in the trace. The raw event includes
  // the timestamp and the pid. The args for the raw event will be in the
  // args table. This table can be used to generate a text version of the
  // trace.
  RawEvents raw_events_;
  AndroidLogs android_log_;

  HeapProfileMappings heap_profile_mappings_;
  HeapProfileFrames heap_profile_frames_;
  HeapProfileCallsites heap_profile_callsites_;
  HeapProfileAllocations heap_profile_allocations_;
};

}  // namespace trace_processor
}  // namespace perfetto

namespace std {

template <>
struct hash<::perfetto::trace_processor::TraceStorage::HeapProfileFrames::Row> {
  using argument_type =
      ::perfetto::trace_processor::TraceStorage::HeapProfileFrames::Row;
  using result_type = size_t;

  result_type operator()(const argument_type& r) const {
    return std::hash<::perfetto::trace_processor::StringId>{}(r.name_id) ^
           std::hash<int64_t>{}(r.mapping_row) ^ std::hash<int64_t>{}(r.rel_pc);
  }
};

template <>
struct hash<
    ::perfetto::trace_processor::TraceStorage::HeapProfileCallsites::Row> {
  using argument_type =
      ::perfetto::trace_processor::TraceStorage::HeapProfileCallsites::Row;
  using result_type = size_t;

  result_type operator()(const argument_type& r) const {
    return std::hash<int64_t>{}(r.depth) ^ std::hash<int64_t>{}(r.parent_id) ^
           std::hash<int64_t>{}(r.frame_row);
  }
};

template <>
struct hash<
    ::perfetto::trace_processor::TraceStorage::HeapProfileMappings::Row> {
  using argument_type =
      ::perfetto::trace_processor::TraceStorage::HeapProfileMappings::Row;
  using result_type = size_t;

  result_type operator()(const argument_type& r) const {
    return std::hash<::perfetto::trace_processor::StringId>{}(r.build_id) ^
           std::hash<int64_t>{}(r.offset) ^ std::hash<int64_t>{}(r.start) ^
           std::hash<int64_t>{}(r.end) ^ std::hash<int64_t>{}(r.load_bias) ^
           std::hash<::perfetto::trace_processor::StringId>{}(r.name_id);
  }
};

}  // namespace std

#endif  // SRC_TRACE_PROCESSOR_TRACE_STORAGE_H_
