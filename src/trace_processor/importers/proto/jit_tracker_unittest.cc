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

#include "src/trace_processor/importers/proto/jit_tracker.h"

#include <cstdint>
#include <optional>
#include <string>

#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/common/address_range.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/stack_profile_tracker.h"
#include "src/trace_processor/storage/stats.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

using ::testing::_;
using ::testing::DoAll;
using ::testing::Eq;
using ::testing::IsEmpty;
using ::testing::Ne;
using ::testing::SaveArg;

class JitTrackerTest : public testing::Test {
 public:
  JitTrackerTest() {
    context_.storage.reset(new TraceStorage());
    context_.stack_profile_tracker.reset(new StackProfileTracker(&context_));
    context_.process_tracker.reset(new ProcessTracker(&context_));
    jit_tracker_ = JitTracker::GetOrCreate(&context_);
  }

 protected:
  MappingId AddMapping(AddressRange range,
                       uint64_t exact_offset = 0,
                       uint64_t load_bias = 0) {
    uint32_t id = context_.storage->stack_profile_mapping_table().row_count();
    StackProfileTracker::CreateMappingParams params;
    params.range = range;
    params.build_id =
        base::StringView(reinterpret_cast<const char*>(&id), sizeof(id));
    params.exact_offset = exact_offset;
    params.start_offset = exact_offset;
    params.load_bias = load_bias;
    std::string name = "Mapping ";
    name += std::to_string(id);
    params.name = base::StringView(name);
    return context_.stack_profile_tracker->InternMapping(params);
  }

  TraceProcessorContext context_;
  JitTracker* jit_tracker_;
};

class MockFrameListener : public JitCache::FrameListener {
 public:
  MOCK_METHOD(void,
              OnFrameCreated,
              (tables::JitCodeTable::Id jit_code_id,
               tables::StackProfileFrameTable::Id frame_id),
              (override));
};

TEST_F(JitTrackerTest, BasicFunctionality) {
  const UniquePid upid = context_.process_tracker->GetOrCreateProcess(1234);
  const UniqueTid utid = context_.process_tracker->UpdateThread(4321, 1234);
  const AddressRange jit_range(0, 1000);
  auto mapping_id = AddMapping(jit_range);
  JitCache* cache = jit_tracker_->CreateJitCache(upid, jit_range);

  const StringId function_name = context_.storage->InternString("Function 1");
  const StringId source_file = context_.storage->InternString("SourceFile");
  const int64_t create_ts = 12345;
  const AddressRange code_range(0, 100);

  MockFrameListener listener;
  EXPECT_CALL(listener, OnFrameCreated(_, _));

  auto code_id =
      cache->LoadCode(create_ts, utid, code_range, function_name,
                      JitCache::SourceLocation{source_file, 10}, &listener);

  auto code = *context_.storage->jit_code_table().FindById(code_id);
  EXPECT_THAT(code.create_ts(), Eq(create_ts));
  EXPECT_THAT(code.max_delete_ts(), Eq(std::nullopt));
  EXPECT_THAT(code.utid(), Eq(utid));
  EXPECT_THAT(code.start_address(),
              Eq(static_cast<int64_t>(code_range.start())));
  EXPECT_THAT(code.size(), Eq(static_cast<int64_t>(code_range.size())));
  EXPECT_THAT(code.function_name(), Eq(function_name));

  auto frame_result = context_.stack_profile_tracker->InternFrame(
      upid, mapping_id, 50, base::StringView());
  EXPECT_THAT(frame_result.is_jitted, Eq(true));

  auto frame = *context_.storage->stack_profile_frame_table().FindById(
      frame_result.frame_id);
  EXPECT_THAT(frame.name(), Eq(function_name));
}

TEST_F(JitTrackerTest, FunctionOverlapUpdatesDeleteTs) {
  const UniquePid upid = context_.process_tracker->GetOrCreateProcess(1234);
  const UniqueTid utid = context_.process_tracker->UpdateThread(4321, 1234);
  const AddressRange jit_range(0, 1000);
  auto mapping_id = AddMapping(jit_range);
  JitCache* cache = jit_tracker_->CreateJitCache(upid, jit_range);

  const StringId function_name_1 = context_.storage->InternString("Function 1");
  const StringId function_name_2 = context_.storage->InternString("Function 2");
  const StringId source_file = context_.storage->InternString("SourceFile");
  const int64_t create_ts_1 = 12345;
  const int64_t create_ts_2 = 23456;
  const AddressRange code_range_1(0, 100);
  const AddressRange code_range_2(50, 200);

  tables::JitCodeTable::Id jit_code_id;
  tables::StackProfileFrameTable::Id jit_frame_id;
  MockFrameListener listener;
  EXPECT_CALL(listener, OnFrameCreated(_, _))
      .WillOnce(DoAll(SaveArg<0>(&jit_code_id), SaveArg<1>(&jit_frame_id)));

  auto code_id_1 =
      cache->LoadCode(create_ts_1, utid, code_range_1, function_name_1,
                      JitCache::SourceLocation{source_file, 10}, &listener);
  auto code_id_2 =
      cache->LoadCode(create_ts_2, utid, code_range_2, function_name_2,
                      JitCache::SourceLocation{source_file, 10}, &listener);
  EXPECT_THAT(code_id_1, Ne(code_id_2));

  auto code_1 = *context_.storage->jit_code_table().FindById(code_id_1);
  auto code_2 = *context_.storage->jit_code_table().FindById(code_id_2);

  // Code 1 has been deleted
  EXPECT_THAT(code_1.create_ts(), Eq(create_ts_1));
  EXPECT_THAT(code_1.max_delete_ts(), Eq(create_ts_2));

  // The only active code is 2 at this point.
  EXPECT_THAT(code_2.create_ts(), Eq(create_ts_2));
  EXPECT_THAT(code_2.max_delete_ts(), Eq(std::nullopt));

  // No frame should mention code 1
  auto frame_result = context_.stack_profile_tracker->InternFrame(
      upid, mapping_id, 50, base::StringView());
  EXPECT_THAT(frame_result.is_jitted, Eq(true));
  auto frame_a = *context_.storage->stack_profile_frame_table().FindById(
      frame_result.frame_id);
  EXPECT_THAT(frame_a.name(), Eq(function_name_2));
  EXPECT_THAT(jit_code_id, Eq(code_id_2));
  EXPECT_THAT(jit_frame_id, Eq(frame_a.id()));

  // Frames for the old code 1 must resolve to unknown function names, i.e.
  // empty.
  EXPECT_THAT(context_.storage->stats().at(stats::jit_unknown_frame).value,
              Eq(0));
  frame_result = context_.stack_profile_tracker->InternFrame(
      upid, mapping_id, 0, base::StringView());
  EXPECT_THAT(context_.storage->stats().at(stats::jit_unknown_frame).value,
              Eq(1));
  EXPECT_THAT(frame_result.is_jitted, Eq(true));
  auto frame_b = *context_.storage->stack_profile_frame_table().FindById(
      frame_result.frame_id);
  EXPECT_THAT(frame_a.id(), Ne(frame_b.id()));
  EXPECT_THAT(context_.storage->GetString(frame_b.name()), IsEmpty());
}

}  // namespace

}  // namespace trace_processor
}  // namespace perfetto
