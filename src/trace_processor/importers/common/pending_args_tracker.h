/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_PENDING_ARGS_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_PENDING_ARGS_TRACKER_H_

#include "perfetto/ext/base/small_vector.h"
#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/args_translation_table.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "src/trace_processor/types/variadic.h"

namespace perfetto {
namespace trace_processor {

// Stores args that cannot be added to an SQL table (and thus BoundInserter)
// straight away.
class PendingArgSet {
 public:
  using UpdatePolicy = ArgsTracker::UpdatePolicy;

  struct Arg {
    StringId flat_key;
    StringId key;
    Variadic val;
    UpdatePolicy update_policy;
  };
  using ArgsList = base::SmallVector<Arg, 16>;

  const ArgsList& GetArgs() const { return args_; }

  void AddArg(StringId key,
              Variadic val,
              UpdatePolicy update_policy = UpdatePolicy::kAddOrUpdate) {
    AddArg(key, key, val, update_policy);
  }

  void AddArg(StringId flat_key,
              StringId key,
              Variadic val,
              UpdatePolicy update_policy = UpdatePolicy::kAddOrUpdate) {
    args_.emplace_back(Arg{flat_key, key, val, update_policy});
  }

  void AppendArgSet(PendingArgSet other) {
    for (auto& arg : other.args_) {
      args_.emplace_back(std::move(arg));
    }
  }

  void Clear() { args_.clear(); }

  // Returns true iff any arg in the set needs translation.
  bool NeedsTranslation(const ArgsTranslationTable& translation_table) const;

 private:
  ArgsList args_;
};

// Tracks args that cannot be added to an SQL table (and thus BoundInserter)
// straight away. The insertion to an SQL table happens when the args are
// flushed. Example use case: some slice args require translation, and the
// translation packet may go after the track event packet in the trace proto.
class PendingArgsTracker {
 public:
  explicit PendingArgsTracker(TraceProcessorContext* context)
      : context_(context) {}

  // Appends the arg set to the existing arg set for the slice (possibly empty).
  void AddArgSet(SliceId slice_id, PendingArgSet arg_set);

  // If no args for the slice need translation, adds slice's pending args to
  // the args table, and removes the slice from pending args. Otherwise, this is
  // a no op, and the actual arg translation + table insertion happens later,
  // when the trace ends.
  void MaybeFlushArgs(SliceId slice_id);

  // Flush pending args for all slices. This should be called when we're sure
  // that all translation table have been read, for example in the end of the
  // trace.
  void FlushArgs();

  size_t GetNextArrayEntryIndex(SliceId slice_id, StringId key);
  size_t IncrementArrayEntryIndex(SliceId slice_id, StringId key);

 private:
  void FlushArgs(SliceId slice_id, const PendingArgSet& arg_set);

  base::FlatHashMap<SliceId, PendingArgSet> slice_args_;
  std::map<std::pair<SliceId, StringId>, size_t> array_indexes_;
  TraceProcessorContext* context_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_PENDING_ARGS_TRACKER_H_
