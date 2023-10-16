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
#include <string>
#include <vector>

#include "perfetto/ext/base/string_view.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/trace_processor/trace_processor_storage.h"
#include "protos/perfetto/trace/chrome/v8.pbzero.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/tables/v8_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "test/gtest_and_gmock.h"

// MATCHER_P2(PointsToV8InstructionStreamImpl, storage, matcher, "") {
//   return ::testing::ExplainMatchResult(
//       ::testing::Optional(matcher),
//       storage->v8_instruction_stream_table().FindById(
//           arg.v8_instruction_stream_id()),
//       result_listener);
// }

MATCHER_P(CreateTs, matcher, "") {
  return ::testing::ExplainMatchResult(matcher, arg.create_ts(),
                                       result_listener);
}

MATCHER_P(DeleteTs, matcher, "") {
  return ::testing::ExplainMatchResult(matcher, arg.delete_ts(),
                                       result_listener);
}

MATCHER_P(RowId, matcher, "") {
  return ::testing::ExplainMatchResult(matcher, arg.id(), result_listener);
}

MATCHER_P2(PointsToV8InstStreamImpl, storage, matcher, "") {
  if (!arg) {
    return false;
  }
  auto frame = storage->v8_stack_frame_table().FindById(*arg);
  if (!frame) {
    return false;
  }
  auto stream = storage->v8_instruction_stream_table().FindById(
      frame->v8_instruction_stream_id());
  return ::testing::ExplainMatchResult(::testing::Optional(matcher), stream,
                                       result_listener);
}

MATCHER_P2(PointsToV8CodeImpl, storage, matcher, "") {
  auto code = storage->v8_code_table().FindById(arg.v8_code_id());
  return ::testing::ExplainMatchResult(::testing::Optional(matcher), code,
                                       result_listener);
}

namespace perfetto {
namespace trace_processor {
namespace {

using testing::AllOf;
using testing::Eq;
using testing::Not;
using testing::Optional;
using testing::Property;

::protozero::ConstBytes ToConstBytes(const std::string& str) {
  return {reinterpret_cast<const uint8_t*>(str.data()), str.size()};
}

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
        kDefaultV8Isolate(InsertV8Isolate(kDefaultUpid)),
        kDefaultV8Function(InsertV8Function("DefaultFunction")),
        kMappingId(context_->storage->mutable_stack_profile_mapping_table()
                       ->Insert({kEmptyString, 0, 0, 0, 1000})
                       .id) {}

  tables::V8IsolateTable::RowReference InsertV8Isolate(
      UniquePid upid = kDefaultUpid) {
    return context_->storage->mutable_v8_isolate_table()
        ->Insert({upid})
        .row_reference;
  }

  tables::V8FunctionTable::RowReference InsertV8Function(
      base::StringView name) {
    return context_->storage->mutable_v8_function_table()
        ->Insert({context_->storage->InternString(name)})
        .row_reference;
  }

  std::string CreateCodeMove(uint64_t from_instruction_start_address,
                             uint64_t to_instruction_start_address,
                             uint64_t instruction_size) {
    protozero::HeapBuffered<protos::pbzero::V8CodeMove> move;
    move->set_from_instruction_start_address(from_instruction_start_address);
    move->set_to_instruction_start_address(to_instruction_start_address);
    move->set_instruction_size_bytes(instruction_size);
    move->Finalize();
    return move.SerializeAsString();
  }

  std::pair<tables::V8CodeTable::RowReference,
            tables::V8InstructionStreamTable::RowReference>
  InsertV8CodeAndV8InstructionStream(
      int64_t timestamp,
      uint64_t start,
      uint64_t size,
      std::optional<tables::V8IsolateTable::Id> v8_isolate_id = std::nullopt) {
    auto v8_code =
        context_->storage->mutable_v8_code_table()
            ->Insert({v8_isolate_id ? *v8_isolate_id : kDefaultV8Isolate.id(),
                      timestamp, std::nullopt, kKind, kDefaultV8Function.id()})
            .row_reference;

    auto v8_instruction_stream =
        context_->storage->mutable_v8_instruction_stream_table()
            ->Insert({v8_code.id(), timestamp, std::nullopt,
                      static_cast<int64_t>(start), static_cast<int64_t>(size)})
            .row_reference;

    return {v8_code, v8_instruction_stream};
  }

  // template <typename RowId>
  // struct TableTraits;

  // template <>
  // struct TableTraits<tables::V8StackFrameTable::Id> {
  //   using Table = tables::V8StackFrameTable;
  //   static const Table& GetTable(TraceStorage& storage) {
  //     return storage.v8_stack_frame_table();
  //   }
  // };

  // template <typename ValueMatcher>
  // class RefRowMatcher {
  //  public:
  //   RefRowMatcher(TraceStorage* storage, const ValueMatcher& value_matcher)
  //       : storage_(storage), value_matcher_(value_matcher) {}

  //   template <typename RowId>
  //   operator ::testing::Matcher<RowId>() const {
  //     return ::testing::Matcher<RowId>(
  //         new Impl<RowId>(storage_, value_matcher_));
  //   }

  //   template <typename RowId>
  //   class Impl : public ::testing::MatcherInterface<RowId> {
  //    public:
  //     using Table = typename TableTraits<RowId>::Table;
  //     using ConstRowReference = typename Table::ConstRowReference;

  //     explicit Impl(TraceStorage* storage, const ValueMatcher& value_matcher)
  //         : table_(TableTraits<RowId>::GetTable(*storage)),
  //           value_matcher_(
  //               ::testing::MatcherCast<ConstRowReference>(value_matcher)) {}

  //     void DescribeTo(::std::ostream* os) const override {
  //       *os << "value ";
  //       value_matcher_.DescribeTo(os);
  //     }

  //     void DescribeNegationTo(::std::ostream* os) const override {
  //       *os << "value ";
  //       value_matcher_.DescribeNegationTo(os);
  //     }

  //     bool MatchAndExplain(
  //         RowId row_id,
  //         ::testing::MatchResultListener* listener) const override {
  //       auto row_ref = table_.FindById(row_id);
  //       if (!row_ref) {
  //         *listener << "which has no associated row";
  //         return false;
  //       }
  //       ::testing::StringMatchResultListener value_listener;
  //       const bool match =
  //           value_matcher_.MatchAndExplain(*row_ref, &value_listener);
  //       *listener << "whose value " << testing::PrintToString(*row_ref)
  //                 << (match ? " matches" : " doesn't match");
  //       if (!value_listener.str().empty() && listener->stream() != nullptr) {
  //         *listener->stream() << ", " << value_listener.str();
  //       }
  //       return match;
  //     }

  //    private:
  //     const Table& table_;
  //     const ::testing::Matcher<ConstRowReference> value_matcher_;
  //   };

  //  private:
  //   TraceStorage* storage_;
  //   const ValueMatcher value_matcher_;
  // };

  // template <typename ValueMatcher>
  // RefRowMatcher<ValueMatcher> IdToRow(const ValueMatcher& value_matcher) {
  //   return RefRowMatcher<ValueMatcher>(context_->storage.get(),
  //   value_matcher);
  // }

  // template <typename ValueMatcher>
  // auto PointsToV8InstructionStream(const ValueMatcher& value_matcher) {
  //   return PointsToV8InstructionStreamImpl(context_->storage.get(),
  //                                          value_matcher);
  // }

  template <typename ValueMatcher>
  auto PointsToV8InstStream(const ValueMatcher& value_matcher) {
    return PointsToV8InstStreamImpl(context_->storage.get(), value_matcher);
  }

  template <typename ValueMatcher>
  auto PointsToV8Code(const ValueMatcher& value_matcher) {
    return PointsToV8CodeImpl(context_->storage.get(), value_matcher);
  }

  std::unique_ptr<TraceProcessorContext> context_;
  const StringId kEmptyString;
  const StringId kKind;
  const tables::V8IsolateTable::RowReference kDefaultV8Isolate;
  const tables::V8FunctionTable::RowReference kDefaultV8Function;
  const tables::StackProfileMappingTable::Id kMappingId;
};

TEST_F(V8TrackerTest, MaybeAddFrame_ReturnsV8Frames) {
  int64_t timestamp = 0;
  constexpr uint64_t kV8CodeStart = 10;
  constexpr uint64_t kV8CodeSize = 100;
  auto v8_instruction_stream =
      InsertV8CodeAndV8InstructionStream(timestamp, kV8CodeStart, kV8CodeSize)
          .second;
  V8Tracker tracker(context_.get());
  tracker.OnCodeCreate(timestamp, v8_instruction_stream);

  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8CodeStart - 1),
              Eq(std::nullopt));
  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8CodeStart),
              Optional(v8_instruction_stream.id()));
  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8CodeStart + kV8CodeSize - 1),
              PointsToV8InstStream(RowId(v8_instruction_stream.id())));
  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8CodeStart + kV8CodeSize),
              Eq(std::nullopt));
}

TEST_F(V8TrackerTest, MaybeAddFrameForSameRelPc_ReturnsSameV8Frame) {
  int64_t timestamp = 0;
  constexpr uint64_t kV8CodeStart = 10;
  constexpr uint64_t kV8CodeSize = 100;
  auto v8_instruction_stream =
      InsertV8CodeAndV8InstructionStream(timestamp, kV8CodeStart, kV8CodeSize)
          .second;
  V8Tracker tracker(context_.get());
  tracker.OnCodeCreate(timestamp, v8_instruction_stream);

  auto frame = tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                       kV8CodeStart);
  EXPECT_THAT(frame, Not(std::nullopt));
  EXPECT_THAT(tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                      kV8CodeStart),
              Eq(frame));
}

TEST_F(V8TrackerTest, NoOverlaps_NoDeallocations) {
  int64_t timestamp = 0;
  V8Tracker tracker(context_.get());

  std::vector<tables::V8InstructionStreamTable::RowReference>
      instruction_streams;
  for (size_t i = 0; i < 4; ++i) {
    instruction_streams.push_back(
        InsertV8CodeAndV8InstructionStream(timestamp, 10 * i, 10).second);
    tracker.OnCodeCreate(timestamp, instruction_streams.back());
  }

  for (const auto& s : instruction_streams) {
    EXPECT_THAT(
        tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                static_cast<uint64_t>(s.instruction_start())),
        Optional(s.id()));
  }
}

TEST_F(V8TrackerTest, OverlappingCode_TreatedAsDeallocation) {
  constexpr int64_t kTimestamp = 0;
  constexpr uint64_t kV8CodeSize = 100;
  constexpr uint64_t kV8OldCodeStart = 0;
  constexpr uint64_t kV8NewCodeStart = kV8OldCodeStart + kV8CodeSize - 1;

  V8Tracker tracker(context_.get());

  auto old_v8_instruction_stream = InsertV8CodeAndV8InstructionStream(
                                       kTimestamp, kV8OldCodeStart, kV8CodeSize)
                                       .second;
  tracker.OnCodeCreate(kTimestamp, old_v8_instruction_stream);
  auto new_v8_instruction_stream = InsertV8CodeAndV8InstructionStream(
                                       kTimestamp, kV8NewCodeStart, kV8CodeSize)
                                       .second;
  tracker.OnCodeCreate(kTimestamp, new_v8_instruction_stream);

  EXPECT_THAT(tracker.MaybeAddV8Frame(kTimestamp, kDefaultUpid, kMappingId,
                                      kV8OldCodeStart),
              Eq(std::nullopt));
  EXPECT_THAT(tracker.MaybeAddV8Frame(kTimestamp, kDefaultUpid, kMappingId,
                                      kV8NewCodeStart - 1),
              Eq(std::nullopt));
  EXPECT_THAT(tracker.MaybeAddV8Frame(kTimestamp, kDefaultUpid, kMappingId,
                                      kV8NewCodeStart),
              PointsToV8InstStream(RowId(new_v8_instruction_stream.id())));
}

TEST_F(V8TrackerTest, CodeInDifferentProcesses_DifferentCodeMaps) {
  int64_t timestamp = 0;

  constexpr UniquePid kOtherPid = kDefaultUpid + 1;
  constexpr uint64_t kV8CodeStart = 0;
  constexpr uint64_t kV8CodeSize = 100;

  V8Tracker tracker(context_.get());

  auto v8_instruction_stream_1 =
      InsertV8CodeAndV8InstructionStream(timestamp, kV8CodeStart, kV8CodeSize)
          .second;
  tracker.OnCodeCreate(timestamp, v8_instruction_stream_1);

  auto v8_instruction_stream_2 =
      InsertV8CodeAndV8InstructionStream(timestamp, kV8CodeStart, kV8CodeSize,
                                         InsertV8Isolate(kOtherPid).id())
          .second;
  tracker.OnCodeCreate(timestamp, v8_instruction_stream_2);

  auto frame_id_1 = tracker.MaybeAddV8Frame(timestamp, kDefaultUpid, kMappingId,
                                            kV8CodeStart);
  auto frame_id_2 =
      tracker.MaybeAddV8Frame(timestamp, kOtherPid, kMappingId, kV8CodeStart);

  EXPECT_THAT(frame_id_1, Not(std::nullopt));
  EXPECT_THAT(frame_id_2, Not(std::nullopt));
  EXPECT_THAT(frame_id_2, Not(frame_id_1));
}

TEST_F(V8TrackerTest, CodeDeallocation_SetsDeleteTs) {
  int64_t kCreateTimestamp = 12;
  constexpr uint64_t kV8CodeStart = 0;
  constexpr uint64_t kV8CodeSize = 100;
  constexpr int64_t kDeleteTimestamp = 100;

  V8Tracker tracker(context_.get());
  auto [v8_code_1, v8_instruction_stream_1] =
      InsertV8CodeAndV8InstructionStream(kCreateTimestamp, kV8CodeStart,
                                         kV8CodeSize);
  tracker.OnCodeCreate(kCreateTimestamp, v8_instruction_stream_1);

  auto [v8_code_2, v8_instruction_stream_2] =
      InsertV8CodeAndV8InstructionStream(kDeleteTimestamp, kV8CodeStart,
                                         kV8CodeSize);
  tracker.OnCodeCreate(kDeleteTimestamp, v8_instruction_stream_2);

  EXPECT_THAT(v8_code_1, CreateTs(Eq(kCreateTimestamp)));
  EXPECT_THAT(v8_code_1, DeleteTs(Optional(Eq(kDeleteTimestamp))));
  EXPECT_THAT(v8_instruction_stream_1, CreateTs(Eq(kCreateTimestamp)));
  EXPECT_THAT(v8_instruction_stream_1,
              DeleteTs(Optional(Eq(kDeleteTimestamp))));
  EXPECT_THAT(v8_code_2, CreateTs(Eq(kDeleteTimestamp)));
  EXPECT_THAT(v8_code_2, DeleteTs(std::nullopt));
  EXPECT_THAT(v8_instruction_stream_2, CreateTs(Eq(kDeleteTimestamp)));
  EXPECT_THAT(v8_instruction_stream_2, DeleteTs(std::nullopt));
}

TEST_F(V8TrackerTest, CodeMove_SetsDeleteTs) {
  int64_t kCreateTimestamp = 12;
  constexpr uint64_t kV8CodeStart = 0;
  constexpr uint64_t kNewV8CodeStart = 200;
  constexpr uint64_t kV8CodeSize = 100;
  constexpr int64_t kDeleteTimestamp = 100;

  V8Tracker tracker(context_.get());
  auto [v8_code, v8_instruction_stream] = InsertV8CodeAndV8InstructionStream(
      kCreateTimestamp, kV8CodeStart, kV8CodeSize);
  tracker.OnCodeCreate(kCreateTimestamp, v8_instruction_stream);
  tracker.OnCodeMove(
      kDeleteTimestamp, kDefaultV8Isolate,
      ToConstBytes(CreateCodeMove(kV8CodeStart, kNewV8CodeStart, kV8CodeSize)));

  EXPECT_THAT(v8_code,
              AllOf(CreateTs(kCreateTimestamp), DeleteTs(std::nullopt)));
  EXPECT_THAT(v8_instruction_stream,
              AllOf(CreateTs(kCreateTimestamp),
                    DeleteTs(Optional(Eq(kDeleteTimestamp)))));

  EXPECT_THAT(tracker.MaybeAddV8Frame(kDeleteTimestamp, kDefaultUpid,
                                      kMappingId, kV8CodeStart),
              std::nullopt);
  EXPECT_THAT(tracker.MaybeAddV8Frame(kDeleteTimestamp, kDefaultUpid,
                                      kMappingId, kNewV8CodeStart),
              PointsToV8InstStream(
                  AllOf(CreateTs(kDeleteTimestamp), DeleteTs(std::nullopt),
                        Not(RowId(v8_instruction_stream.id())))));
}

TEST_F(V8TrackerTest, CodeMoveWithOverlaps_DeletesCodeOverlaps) {
  constexpr int64_t kCreateTimestamp = 0;
  constexpr uint64_t kV8CodeStart = 0;
  constexpr uint64_t kV8CodeSize = 100;
  constexpr uint64_t kNewV8CodeStart = kV8CodeStart + kV8CodeSize + 1;
  constexpr int64_t kDeleteTimestamp = 100;

  V8Tracker tracker(context_.get());
  std::vector<std::pair<tables::V8CodeTable::RowReference,
                        tables::V8InstructionStreamTable::RowReference>>
      rows;
  for (uint64_t i = 0; i < 4; ++i) {
    rows.push_back(InsertV8CodeAndV8InstructionStream(
        kCreateTimestamp, kV8CodeStart + i * kV8CodeSize, kV8CodeSize));
    tracker.OnCodeCreate(kCreateTimestamp, rows.back().second);
  }

  // Code[0] is moved, code[1] and code[2] get deleted due to overlap
  tracker.OnCodeMove(
      kDeleteTimestamp, kDefaultV8Isolate,
      ToConstBytes(CreateCodeMove(kV8CodeStart, kNewV8CodeStart, kV8CodeSize)));

  EXPECT_THAT(rows[0].first, DeleteTs(std::nullopt));
  EXPECT_THAT(rows[0].second, DeleteTs(kDeleteTimestamp));
  EXPECT_THAT(rows[1].first, DeleteTs(kDeleteTimestamp));
  EXPECT_THAT(rows[1].second, DeleteTs(kDeleteTimestamp));
  EXPECT_THAT(rows[2].first, DeleteTs(kDeleteTimestamp));
  EXPECT_THAT(rows[2].second, DeleteTs(kDeleteTimestamp));
  EXPECT_THAT(rows[3].first, DeleteTs(std::nullopt));
  EXPECT_THAT(rows[3].second, DeleteTs(std::nullopt));

  EXPECT_THAT(tracker.MaybeAddV8Frame(kDeleteTimestamp, kDefaultUpid,
                                      kMappingId, kNewV8CodeStart),
              PointsToV8InstStream(PointsToV8Code(
                  AllOf(DeleteTs(std::nullopt), RowId(rows[0].first.id())))));
}

TEST_F(V8TrackerTest,
       CodeMoveForUnknownInstructionStream_OnlyDeletesCodeOverlaps) {
  int64_t kCreateTimestamp = 12;
  constexpr uint64_t kV8CodeStart = 0;
  constexpr uint64_t kV8CodeSize = 100;
  constexpr int64_t kDeleteTimestamp = 100;

  V8Tracker tracker(context_.get());
  std::vector<std::pair<tables::V8CodeTable::RowReference,
                        tables::V8InstructionStreamTable::RowReference>>
      rows;
  for (uint64_t i = 0; i < 5; ++i) {
    rows.push_back(InsertV8CodeAndV8InstructionStream(
        kCreateTimestamp, kV8CodeStart + i * kV8CodeSize, kV8CodeSize));
    tracker.OnCodeCreate(kCreateTimestamp, rows.back().second);
  }

  // Wrong from_instruction_start
  tracker.OnCodeMove(
      kDeleteTimestamp, kDefaultV8Isolate,
      ToConstBytes(CreateCodeMove(
          kV8CodeStart + 1,
          static_cast<uint64_t>(rows[1].second.instruction_start()),
          kV8CodeSize)));

  EXPECT_THAT(rows[0].first, DeleteTs(std::nullopt));
  EXPECT_THAT(rows[0].second, DeleteTs(std::nullopt));
  EXPECT_THAT(rows[1].first, DeleteTs(kDeleteTimestamp));
  EXPECT_THAT(rows[1].second, DeleteTs(kDeleteTimestamp));
  EXPECT_THAT(rows[2].first, DeleteTs(std::nullopt));
  EXPECT_THAT(rows[2].second, DeleteTs(std::nullopt));

  // Wrong to_instruction_size
  tracker.OnCodeMove(
      kDeleteTimestamp, kDefaultV8Isolate,
      ToConstBytes(CreateCodeMove(
          kV8CodeStart,
          static_cast<uint64_t>(rows[2].second.instruction_start()),
          2 * kV8CodeSize)));

  EXPECT_THAT(rows[0].first, DeleteTs(std::nullopt));
  EXPECT_THAT(rows[0].second, DeleteTs(std::nullopt));
  EXPECT_THAT(rows[2].first, DeleteTs(kDeleteTimestamp));
  EXPECT_THAT(rows[2].second, DeleteTs(kDeleteTimestamp));
  EXPECT_THAT(rows[3].first, DeleteTs(kDeleteTimestamp));
  EXPECT_THAT(rows[3].second, DeleteTs(kDeleteTimestamp));
  EXPECT_THAT(rows[4].first, DeleteTs(std::nullopt));
  EXPECT_THAT(rows[4].second, DeleteTs(std::nullopt));
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
