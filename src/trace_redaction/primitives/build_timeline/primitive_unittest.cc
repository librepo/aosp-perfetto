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

#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/trace/trace.gen.h"
#include "src/base/test/utils.h"
#include "src/trace_redaction/framework/context.h"
#include "src/trace_redaction/primitives/build_timeline/primitive.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::redaction {

namespace {

/**
 * "jank_high_cpu.trimmed.pftrace" is a trimmed down trace. It has been trimmed
 * down to 5 MB. When larger, the tests took too long to run.
 */
constexpr std::string_view kTracePath =
    "test/data/trace_redaction/jank_high_cpu.trimmed.pftrace";

base::StatusOr<std::string> LoadProto() {
  const std::basic_string<char> relative_path(kTracePath.cbegin(),
                                              kTracePath.cend());

  const auto& path = perfetto::base::GetTestDataPath(relative_path);

  base::ScopedFstream f(std::fopen(path.c_str(), "re"));

  if (!f) {
    return base::ErrStatus("Failed to open proto file.");
  }

  std::string trace_proto;

  if (!base::ReadFileStream(*f, &trace_proto)) {
    return base::ErrStatus("Failed to read proto file.");
  }

  return trace_proto;
}

}  // namespace

TEST(BuildTimeline, ReportsErrorIfTimelineIsAlreadyPresent) {
  protos::gen::Trace trace;

  trace_redaction::Context context;
  context.timeline = std::make_unique<trace_redaction::Timeline>();

  ASSERT_FALSE(perfetto::trace_redaction::BuildTimeline(&context, &trace).ok());
}

TEST(BuildTimeline, SetTimelineComponent) {
  auto proto = LoadProto();
  ASSERT_TRUE(proto.ok());

  protos::gen::Trace trace;
  ASSERT_TRUE(trace.ParseFromString(proto.value()));

  trace_redaction::Context context;
  ASSERT_TRUE(perfetto::trace_redaction::BuildTimeline(&context, &trace).ok());
  ASSERT_NE(context.timeline, nullptr);
}

TEST(BuildTimeline, FindsAllThreads) {
  auto proto = LoadProto();
  ASSERT_TRUE(proto.ok());

  protos::gen::Trace trace;
  ASSERT_TRUE(trace.ParseFromString(proto.value()));

  trace_redaction::Context context;
  ASSERT_TRUE(perfetto::trace_redaction::BuildTimeline(&context, &trace).ok());
  ASSERT_NE(context.timeline, nullptr);

  // SELECT COUNT(tid) FROM thread -> 23893
  //
  // Event though trace processor say there are 23893 threads, trace redaction
  // reports some duplicates that trace processor does not report:
  //
  // * Trace process is taking rename events into account, this primitive is
  //   not taking rename events into account.
  //
  // Trace processor reports:
  //
  //    6860: null
  //
  //    6882: trigger_perfett
  //
  //    6691: null
  //
  // Trace Redaction reports:
  //
  //    6860: 'InteractionJank'
  //          '/system/bin/trigger_perfetto'
  //
  //    6862: 'binder:6699_2'
  //           null
  //
  //    6691: '/system/bin/heapprofd'
  //          'erofs_worker/2'
  ASSERT_EQ(context.timeline->Count(), 23893u + 3u);
}

}  // namespace perfetto::redaction
