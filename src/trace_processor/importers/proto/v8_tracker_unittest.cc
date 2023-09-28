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

#include "src/trace_processor/importers/proto/v8_tracker.h"
#include <cstdint>
#include <memory>
#include <optional>

#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/tables/v8_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "test/gtest_and_gmock.h"

MATCHER_P(OptionalFramePointsToCodeRow, context, "") {
  if (!std::get<0>(arg).has_value()) {
    return false;
  }
  auto frame =
      context->storage->v8_stack_frame_table().FindById(*std::get<0>(arg));
  if (!frame) {
    return false;
  }
  return frame->v8_code_id() == std::get<1>(arg).id();
}

namespace perfetto {
namespace trace_processor {
namespace {

using testing::Eq;
using testing::Ne;
using testing::Optional;
using testing::Pointwise;
using testing::Property;

class V8TrackerTest : public ::testing::Test {
 protected:
  static constexpr UniquePid kDefaultUpid = 123;
  V8TrackerTest()
      : context_([]() {
          auto context = std::make_unique<TraceProcessorContext>();
          context->storage = std::make_unique<TraceStorage>();
          return context;
        }()),
        kEmptyString(context_->storage->InternString("")),
        kKind(context_->storage->InternString("kind")),
        kDefaultV8IsolateId(InsertV8Isolate(kDefaultUpid)),
        kMappingId(context_->storage->mutable_stack_profile_mapping_table()
                       ->Insert({kEmptyString, 0, 0, 0, 1000})
                       .id) {}

  tables::V8IsolateTable::Id InsertV8Isolate(UniquePid upid = kDefaultUpid) {
    return context_->storage->mutable_v8_isolate_table()->Insert({upid}).id;
  }

  tables::V8CodeTable::RowReference InsertV8Code(
      int64_t timestamp,
      uint64_t start,
      uint64_t size,
      std::optional<tables::V8IsolateTable::Id> v8_isolate_id = std::nullopt) {
    return context_->storage->mutable_v8_code_table()
        ->Insert({v8_isolate_id ? *v8_isolate_id : kDefaultV8IsolateId,
                  timestamp, std::nullopt, kKind, static_cast<int64_t>(start),
                  static_cast<int64_t>(size)})
        .row_reference;
  }

  std::unique_ptr<TraceProcessorContext> context_;
  const StringId kEmptyString;
  const StringId kKind;
  const tables::V8IsolateTable::Id kDefaultV8IsolateId;
  const tables::StackProfileMappingTable::Id kMappingId;
};

TEST_F(V8TrackerTest, MaybeAddFrame_ReturnsV8Frames) {
  int64_t timestamp = 0;
  constexpr uint64_t kV8CodeStart = 10;
  constexpr uint64_t kV8CodeSize = 100;
  auto v8_code = InsertV8Code(timestamp, kV8CodeStart, kV8CodeSize);
  V8Tracker tracker(context_.get());
  tracker.OnCodeLoad(timestamp, v8_code);

  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8CodeStart - 1),
              Eq(std::nullopt));
  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8CodeStart),
              Ne(std::nullopt));
  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8CodeStart + kV8CodeSize - 1),
              Ne(std::nullopt));
  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8CodeStart + kV8CodeSize),
              Eq(std::nullopt));
}

TEST_F(V8TrackerTest, MaybeAddFrameForSameRelPc_ReturnsSameV8Frame) {
  int64_t timestamp = 0;
  constexpr uint64_t kV8CodeStart = 10;
  constexpr uint64_t kV8CodeSize = 100;
  auto v8_code = InsertV8Code(timestamp, kV8CodeStart, kV8CodeSize);
  V8Tracker tracker(context_.get());
  tracker.OnCodeLoad(timestamp, v8_code);

  auto frame = tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                       kV8CodeStart);
  EXPECT_THAT(frame, Ne(std::nullopt));
  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8CodeStart),
              Eq(frame));
}

TEST_F(V8TrackerTest, NoOverlaps_NoDeallocations) {
  int64_t timestamp = 0;
  V8Tracker tracker(context_.get());

  std::vector<tables::V8CodeTable::RowReference> v8_code;
  for (size_t i = 0; i < 4; ++i) {
    v8_code.push_back(InsertV8Code(timestamp, 10 * i, 10));
    tracker.OnCodeLoad(timestamp, v8_code.back());
  }

  std::vector<std::optional<tables::V8StackFrameTable::Id>> frames;
  for (const auto& c : v8_code) {
    frames.push_back(tracker.MaybeAddV8Frame(
        timestamp, kDefaultUpid, kMappingId, static_cast<uint64_t>(c.start())));
  }

  EXPECT_THAT(frames,
              Pointwise(OptionalFramePointsToCodeRow(context_.get()), v8_code));
}

TEST_F(V8TrackerTest, OverlappingCode_TreatedAsDeallocation) {
  int64_t timestamp = 0;

  constexpr uint64_t kV8CodeSize = 100;
  constexpr uint64_t kV8OldCodeStart = 0;
  constexpr uint64_t kV8NewCodeStart = kV8OldCodeStart + kV8CodeSize - 1;

  V8Tracker tracker(context_.get());

  auto old_v8_code = InsertV8Code(timestamp, kV8OldCodeStart, kV8CodeSize);
  tracker.OnCodeLoad(timestamp, old_v8_code);
  auto new_v8_code = InsertV8Code(timestamp, kV8NewCodeStart, kV8CodeSize);
  tracker.OnCodeLoad(timestamp, new_v8_code);

  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8OldCodeStart),
              Eq(std::nullopt));
  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8NewCodeStart - 1),
              Eq(std::nullopt));
  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8NewCodeStart),
              Ne(std::nullopt));
}

TEST_F(V8TrackerTest, CodeInDifferentProcesses_DifferentCodeMaps) {
  int64_t timestamp = 0;

  constexpr UniquePid kOtherPid = kDefaultUpid + 1;
  constexpr uint64_t kV8CodeStart = 0;
  constexpr uint64_t kV8CodeSize = 100;

  V8Tracker tracker(context_.get());

  auto v8_code_1 = InsertV8Code(timestamp, kV8CodeStart, kV8CodeSize);
  tracker.OnCodeLoad(timestamp, v8_code_1);

  auto v8_code_2 = InsertV8Code(timestamp, kV8CodeStart, kV8CodeSize,
                                InsertV8Isolate(kOtherPid));
  tracker.OnCodeLoad(timestamp, v8_code_2);

  auto frame_1 = tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                         kV8CodeStart);
  auto frame_2 =
      tracker.MaybeAddV8Frame(timestamp, kOtherPid, kMappingId, kV8CodeStart);

  EXPECT_THAT(frame_1, Ne(std::nullopt));
  EXPECT_THAT(frame_2, Ne(std::nullopt));
  EXPECT_THAT(frame_2, Ne(frame_1));
}

TEST_F(V8TrackerTest, CodeDeallocation_SetsDeleteTs) {
  int64_t kCreateTimestamp = 12;
  constexpr uint64_t kV8CodeStart = 0;
  constexpr uint64_t kV8CodeSize = 100;
  constexpr int64_t kDeleteTimestamp = 100;

  V8Tracker tracker(context_.get());
  auto v8_code_1 = InsertV8Code(kCreateTimestamp, kV8CodeStart, kV8CodeSize);
  tracker.OnCodeLoad(kCreateTimestamp, v8_code_1);

  auto v8_code_2 = InsertV8Code(kDeleteTimestamp, kV8CodeStart, kV8CodeSize);
  tracker.OnCodeLoad(kDeleteTimestamp, v8_code_2);

  EXPECT_THAT(v8_code_1, Property(&tables::V8CodeTable::RowReference::create_ts,
                                  Eq(kCreateTimestamp)));
  EXPECT_THAT(v8_code_1, Property(&tables::V8CodeTable::RowReference::delete_ts,
                                  Optional(Eq(kDeleteTimestamp))));
  EXPECT_THAT(v8_code_2, Property(&tables::V8CodeTable::RowReference::create_ts,
                                  Eq(kDeleteTimestamp)));
  EXPECT_THAT(v8_code_2, Property(&tables::V8CodeTable::RowReference::delete_ts,
                                  std::nullopt));
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
