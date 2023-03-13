// Copyright (C) 2023 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "src/trace_processor/prelude/functions/layout_functions.h"

#include <queue>
#include <vector>
#include "perfetto/ext/base/status_or.h"
#include "perfetto/trace_processor/basic_types.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::trace_processor {

namespace {

constexpr char kFunctionName[] = "EXPERIMENTAL_LAYOUT";

void SetSqliteError(sqlite3_context* ctx, const base::Status& status) {
  PERFETTO_CHECK(!status.ok());
  sqlite3_result_error(ctx, status.c_message(), -1);
}

void SetSqliteError(sqlite3_context* ctx,
                    const std::string& function_name,
                    const base::Status& status) {
  SetSqliteError(ctx, base::ErrStatus("%s: %s", function_name.c_str(),
                                      status.c_message()));
}

class SlicePacker {
 public:
  SlicePacker() {}

  base::Status AddSlice(int64_t timestamp, int64_t duration) {
    if (have_seen_remove_slice_) {
      return base::ErrStatus(
          R"(%s operates over prefixes of slices.
Please specify "between unbounded preceding and current row" as window clause.
)",
          kFunctionName);
    }
    if (timestamp < last_seen_timestamp_) {
      return base::ErrStatus(
          R"(Passed slices are in incorrect order: 
%s requires timestamps to be sorted.  
Please specify ORDER BY ts in the window clause.
)",
          kFunctionName);
    }
    last_seen_timestamp_ = timestamp;
    ProcessPrecedingEvents(timestamp);
    size_t depth = SelectAvailableDepth(duration > 0);
    if (duration > 0) {
      slice_ends_.push({timestamp + duration, depth});
    }
    last_depth_ = depth;
    return base::OkStatus();
  }

  void RemoveSlice() { have_seen_remove_slice_ = true; }

  size_t GetLastDepth() { return last_depth_; }

 private:
  struct SliceEnd {
    int64_t timestamp;
    size_t depth;
  };

  struct SliceEndCompare {
    bool operator()(const SliceEnd& lhs, const SliceEnd& rhs) {
      return lhs.timestamp > rhs.timestamp;
    }
  };

  void ProcessPrecedingEvents(int64_t timestamp) {
    while (!slice_ends_.empty() && slice_ends_.top().timestamp <= timestamp) {
      is_depth_busy_[slice_ends_.top().depth] = false;
      slice_ends_.pop();
    }
  }

  size_t SelectAvailableDepth(bool new_state) {
    for (size_t i = 0; i < is_depth_busy_.size(); ++i) {
      if (!is_depth_busy_[i]) {
        is_depth_busy_[i] = new_state;
        return i;
      }
    }
    size_t depth = is_depth_busy_.size();
    is_depth_busy_.push_back(new_state);
    return depth;
  }

  bool have_seen_remove_slice_ = false;
  int64_t last_seen_timestamp_ = 0;
  std::vector<bool> is_depth_busy_;
  std::priority_queue<SliceEnd, std::vector<SliceEnd>, SliceEndCompare>
      slice_ends_;
  size_t last_depth_ = 0;
};

base::StatusOr<SlicePacker*> GetAggregationContext(sqlite3_context* ctx) {
  SlicePacker** packer = static_cast<SlicePacker**>(
      sqlite3_aggregate_context(ctx, sizeof(SlicePacker*)));
  if (!packer) {
    return base::ErrStatus("Failed to allocate aggregate context");
  }

  if (!*packer) {
    std::unique_ptr<SlicePacker> context = std::make_unique<SlicePacker>();
    *packer = context.release();
  }
  return *packer;
}

base::Status Step(sqlite3_context* ctx, size_t argc, sqlite3_value** argv) {
  base::StatusOr<SlicePacker*> slice_packer = GetAggregationContext(ctx);
  RETURN_IF_ERROR(slice_packer);

  base::StatusOr<SqlValue> timestamp = sqlite_utils::ExtractArgument(
      argc, argv, "timestamp", 0, SqlValue::kLong);
  RETURN_IF_ERROR(timestamp);

  base::StatusOr<SqlValue> duration =
      sqlite_utils::ExtractArgument(argc, argv, "duration", 1, SqlValue::kLong);
  RETURN_IF_ERROR(duration);

  slice_packer.value()->AddSlice(timestamp.value().AsLong(),
                                 duration.value().AsLong());

  return base::OkStatus();
}

void StepWrapper(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
  PERFETTO_CHECK(argc >= 0);

  base::Status status = Step(ctx, static_cast<size_t>(argc), argv);
  if (!status.ok()) {
    SetSqliteError(ctx, kFunctionName, status);
  }
}

void FinalWrapper(sqlite3_context* ctx) {
  base::StatusOr<SlicePacker*> slice_packer = GetAggregationContext(ctx);
  if (!slice_packer.ok()) {
    SetSqliteError(ctx, kFunctionName, slice_packer.status());
  }
  sqlite3_result_int64(
      ctx, static_cast<int64_t>(slice_packer.value()->GetLastDepth()));
  delete slice_packer.value();
}

void ValueWrapper(sqlite3_context* ctx) {
  base::StatusOr<SlicePacker*> slice_packer = GetAggregationContext(ctx);
  if (!slice_packer.ok()) {
    SetSqliteError(ctx, kFunctionName, slice_packer.status());
  }
  sqlite3_result_int64(
      ctx, static_cast<int64_t>(slice_packer.value()->GetLastDepth()));
}

void InverseWrapper(sqlite3_context* ctx, int, sqlite3_value**) {
  base::StatusOr<SlicePacker*> slice_packer = GetAggregationContext(ctx);
  if (!slice_packer.ok())
    return;
  return slice_packer.value()->RemoveSlice();
}

}  // namespace

base::Status LayoutFunctions::Register(sqlite3* db,
                                       TraceProcessorContext* context) {
  int flags = SQLITE_UTF8 | SQLITE_DETERMINISTIC;
  int ret = sqlite3_create_window_function(
      db, "EXPERIMENTAL_LAYOUT", 2, flags, context, StepWrapper, FinalWrapper,
      ValueWrapper, InverseWrapper, nullptr);
  if (ret != SQLITE_OK) {
    return base::ErrStatus("Unable to register function with name %s",
                           kFunctionName);
  }
  return base::OkStatus();
}

}  // namespace perfetto::trace_processor
