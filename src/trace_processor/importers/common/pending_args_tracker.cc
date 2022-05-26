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

#include "src/trace_processor/importers/common/pending_args_tracker.h"

namespace perfetto {
namespace trace_processor {

bool PendingArgSet::NeedsTranslation(
    const ArgsTranslationTable& translation_table) const {
  return std::any_of(
      args_.begin(), args_.end(), [&translation_table](const Arg& arg) {
        return translation_table.NeedsTranslation(arg.key, arg.val.type);
      });
}

void PendingArgsTracker::MaybeFlushArgs(SliceId slice_id) {
  auto* arg_set = slice_args_.Find(slice_id);
  if (arg_set &&
      !arg_set->NeedsTranslation(*context_->args_translation_table)) {
    FlushArgs(slice_id, *arg_set);
    // Calling slice_args_.Erase makes trace prasing much slower - 10x
    // difference for some traces in diff tests. So just clearing the list of
    // args instead, so that the same args don't get flushed again when the
    // trace ends.
    *arg_set = PendingArgSet();
  }
}

void PendingArgsTracker::AddArgSet(SliceId slice_id, PendingArgSet arg_set) {
  auto* existing_set = slice_args_.Find(slice_id);
  if (existing_set) {
    existing_set->AppendArgSet(std::move(arg_set));
  } else {
    slice_args_.Insert(slice_id, std::move(arg_set));
  }
}

void PendingArgsTracker::FlushArgs() {
  for (auto it = slice_args_.GetIterator(); it; ++it) {
    FlushArgs(it.key(), it.value());
  }
  slice_args_.Clear();
}

void PendingArgsTracker::FlushArgs(SliceId slice_id,
                                   const PendingArgSet& arg_set) {
  const auto& args = arg_set.GetArgs();
  if (args.empty()) {
    return;
  }
  ArgsTracker tracker(context_);
  auto inserter = tracker.AddArgsTo(slice_id);
  for (const auto& arg : args) {
    if (context_->args_translation_table->TranslateArg(arg.key, arg.val,
                                                       inserter)) {
      continue;
    }
    inserter.AddArg(arg.flat_key, arg.key, arg.val, arg.update_policy);
  }
}

size_t PendingArgsTracker::GetNextArrayEntryIndex(SliceId slice_id,
                                                  StringId key) {
  return array_indexes_[std::make_pair(slice_id, key)];
}

size_t PendingArgsTracker::IncrementArrayEntryIndex(SliceId slice_id,
                                                    StringId key) {
  return ++array_indexes_[std::make_pair(slice_id, key)];
}

}  // namespace trace_processor
}  // namespace perfetto
