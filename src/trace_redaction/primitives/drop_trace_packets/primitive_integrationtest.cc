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

#include <cstdio>
#include <fstream>
#include <string>

#include "packet_filter.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/trace/trace.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/base/test/utils.h"
#include "src/trace_redaction/framework/context.h"
#include "src/trace_redaction/primitives/drop_trace_packets/primitive.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_redaction {

namespace {

constexpr std::string_view kTracePath =
    "test/data/trace_redaction/jank_high_cpu.pftrace";

using Trace_Decoder = protos::pbzero::Trace_Decoder;
using TracePacket_Decoder = protos::pbzero::TracePacket_Decoder;

class DropTracePacketsIntegrationTest : public testing::Test {
 public:
  void SetUp() override;

  trace_redaction::Context context_;

  base::StatusOr<std::string> raw_buffer_ = base::ErrStatus("Value never set.");
};

void DropTracePacketsIntegrationTest::SetUp() {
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

// Every packet left in the trace after calling DropTracePackets() should pass
// the ShouldKeepPacket() check.
TEST_F(DropTracePacketsIntegrationTest, DroppedPacketsDontAppearInTrace) {
  ASSERT_TRUE(raw_buffer_.ok());

  auto result = perfetto::trace_redaction::DropTracePackets(
      &context_, &raw_buffer_.value());
  ASSERT_TRUE(result.ok());

  Trace_Decoder trace_decoder(raw_buffer_.value());

  for (auto tpit = trace_decoder.packet(); tpit; ++tpit) {
    TracePacket_Decoder trace_packet_decoder(tpit->as_bytes());
    ASSERT_TRUE(ShouldIncludePacket(trace_packet_decoder));
  }
}

}  // namespace
}  // namespace perfetto::trace_redaction
