/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/trace_processor/importers/systrace/systrace_trace_parser.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

TEST(SystraceTraceParserTest, BadInput) {
  TraceProcessorContext ctx;
  ctx.storage.reset(new TraceStorage());
  SystraceTraceParser parser(&ctx);
  std::string s = std::string(23, ' ') + "-1" + std::string(365, ' ') + "\n";
  std::unique_ptr<uint8_t[]> buf(new uint8_t[s.size()]);
  memcpy(buf.get(), s.data(), s.size());
  parser.Parse(std::move(buf), s.size());
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
