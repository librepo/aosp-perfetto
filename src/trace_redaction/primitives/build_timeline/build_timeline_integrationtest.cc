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

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>

#include "build_timeline.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/status_or.h"
#include "src/base/test/utils.h"
#include "src/trace_redaction/framework/context.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_redaction {
namespace {

// Find all re-used tids.
//
// >> SELECT *
//    FROM thread
//    WHERE tid IN (SELECT tid FROM thread GROUP BY tid HAVING COUNT(tid) > 1)
//    ORDER BY tid
constexpr std::string_view kTracePath =
    "test/data/trace_redaction/jank_high_cpu.pftrace";

class BuildTimelineIntegrationTest : public testing::Test {
 public:
  void SetUp() override;
  base::StatusOr<std::string> raw_buffer_ = base::ErrStatus("Value never set.");
};

void BuildTimelineIntegrationTest::SetUp() {
  const std::basic_string<char> relative_path(kTracePath.cbegin(),
                                              kTracePath.cend());
  const auto& path = perfetto::base::GetTestDataPath(relative_path);
  base::ScopedFstream f(std::fopen(path.c_str(), "re"));
  std::string trace_proto;
  if (f && base::ReadFileStream(*f, &trace_proto)) {
    raw_buffer_ = std::move(trace_proto);
    return;
  }
  raw_buffer_ = base::ErrStatus("Failed to open/read the proto file.");
}

TEST_F(BuildTimelineIntegrationTest, PopulatesContextTimeline) {
  ASSERT_TRUE(raw_buffer_.ok());

  const protos::pbzero::Trace::Decoder decoder(raw_buffer_.value());

  Context context;
  const BuildTimeline builder;
  const auto result = builder.Invoke(decoder, &context);

  ASSERT_TRUE(result.ok());
  ASSERT_NE(context.general_timeline_, nullptr);
}

TEST_F(BuildTimelineIntegrationTest, CannotBuildTimelineTwice) {
  ASSERT_TRUE(raw_buffer_.ok());

  const protos::pbzero::Trace::Decoder decoder(raw_buffer_.value());

  Context context;
  const BuildTimeline builder;
  ASSERT_TRUE(builder.Invoke(decoder, &context).ok());
  ASSERT_FALSE(builder.Invoke(decoder, &context).ok());
}

TEST_F(BuildTimelineIntegrationTest, HandleTgidChangeViaProcessTree) {
  ASSERT_TRUE(raw_buffer_.ok());

  // In the jank high cpu tarce, tid 2132 changes thread groups (from 2933 to
  // 1346) via a new process tree thread.
  constexpr int32_t tid = 2132;

  constexpr int32_t left_tgid = 2933;
  constexpr int32_t right_tgid = 1346;

  // Timestamp where tid 2132 is reasigned to tgid 1346.
  constexpr uint64_t change_ts = 338639071428170;

  const protos::pbzero::Trace::Decoder decoder(raw_buffer_.value());

  Context context;

  const BuildTimeline builder;
  const auto result = builder.Invoke(decoder, &context);
  ASSERT_TRUE(result.ok());

  // The first span should have an open left bounds and closed right bounds.
  // The second span should have a closed left bounds and open right bounds.
  //
  // ... ---[ tgid 2933 ]---||---[ tgid 1346 ]--- ...
  //                        ||
  //                        |ts: 338639071428170

  auto left_span = context.general_timeline_->QueryPid(change_ts - 1, tid);
  ASSERT_TRUE(left_span.has_value());
  ASSERT_EQ(left_span->ppid_, left_tgid);
  ASSERT_FALSE(left_span->start_.has_value());
  ASSERT_EQ(left_span->end_, change_ts);

  auto right_span = context.general_timeline_->QueryPid(change_ts + 1, tid);
  ASSERT_TRUE(right_span.has_value());
  ASSERT_EQ(right_span->ppid_, right_tgid);
  ASSERT_EQ(right_span->start_, change_ts);
  ASSERT_FALSE(right_span->end_.has_value());
}

TEST_F(BuildTimelineIntegrationTest, DuplicateProcessTreeEntriesDontCreateNewSpans) {
  ASSERT_TRUE(raw_buffer_.ok());

  // In jank high cpu, tid 12 appears in multiple process trees (e.g.
  // ts=333723404969479 and ts=333746042630093). The span should not change
  // when the second process tree appears.
  constexpr int32_t tid = 12;

  // When pid:12 ppid:2 first appeared in the jank high cpu trace.
  constexpr uint64_t first_ts = 333723404969479;

  // When pid:12 ppid:2 appears again.
  constexpr uint64_t second_ts = 333746042630093;

  const protos::pbzero::Trace::Decoder decoder(raw_buffer_.value());

  Context context;

  const BuildTimeline builder;
  const auto result = builder.Invoke(decoder, &context);
  ASSERT_TRUE(result.ok());

  auto first_span = context.general_timeline_->QueryPid(first_ts + 1, tid);
  ASSERT_TRUE(first_span.has_value());

  // The second process tree should not have cut off the original span, to
  // their values should be the same.
  auto same_span = context.general_timeline_->QueryPid(second_ts + 1, tid);
  ASSERT_TRUE(first_span.has_value());

  ASSERT_EQ(same_span->pid_, first_span->pid_);
  ASSERT_EQ(same_span->ppid_, first_span->ppid_);
  ASSERT_EQ(same_span->uid_, first_span->uid_);
  ASSERT_EQ(same_span->start_, first_span->start_);
  ASSERT_EQ(same_span->end_, first_span->end_);
}

TEST_F(BuildTimelineIntegrationTest, TaskNewTaskStartsNewSpan) {
  ASSERT_TRUE(raw_buffer_.ok());

  // The pid first appears in a process tree. The pid is later re-used when a
  // new task is created.
  constexpr int32_t tid = 6860;

  constexpr int32_t process_tree_ppid = 2066;

  // In the jank high cpu trace, tid 6860 is started by 2096 at 339417190930487
  // via task_newtask.
  constexpr int32_t task_newtask_tgid = 2096;

  constexpr uint64_t added_ts = 339417190930487;

  const protos::pbzero::Trace::Decoder decoder(raw_buffer_.value());

  Context context;

  const BuildTimeline builder;
  const auto result = builder.Invoke(decoder, &context);
  ASSERT_TRUE(result.ok());

  const auto before = context.general_timeline_->QueryPid(added_ts - 1, tid);
  ASSERT_TRUE(before.has_value());
  ASSERT_EQ(before->ppid_, process_tree_ppid);

  // The task_newtask should have closed the old span and created a new one.
  auto after = context.general_timeline_->QueryPid(added_ts + 1, tid);
  ASSERT_TRUE(after.has_value());
  ASSERT_EQ(after->ppid_, task_newtask_tgid);
}

TEST_F(BuildTimelineIntegrationTest, SchedProcessFreeEndsOldSpan) {
  ASSERT_TRUE(raw_buffer_.ok());

  // In the jank high cpu trace, tid 6860 is freed at 339417190930487 via
  // shed_process_free. shed_process_free does not have a tgid value, but that
  // value should have been set when created.
  constexpr int32_t tid = 6860;
  constexpr uint64_t freed_ts = 339417270363389;

  const protos::pbzero::Trace::Decoder decoder(raw_buffer_.value());

  Context context;

  const BuildTimeline builder;
  const auto result = builder.Invoke(decoder, &context);
  ASSERT_TRUE(result.ok());

  const auto before = context.general_timeline_->QueryPid(freed_ts - 1, tid);
  ASSERT_TRUE(before.has_value());
  ASSERT_EQ(before->pid_, tid);
  ASSERT_EQ(before->end_, freed_ts);

  auto after = context.general_timeline_->QueryPid(freed_ts + 1, tid);
  ASSERT_FALSE(after.has_value());
}

}  // namespace
}  // namespace perfetto::trace_redaction
