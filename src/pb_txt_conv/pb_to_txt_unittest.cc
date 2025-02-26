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

#include "perfetto/base/compiler.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/config/trace_config.gen.h"
#include "protos/perfetto/perfetto_sql/structured_query.pbzero.h"
#include "src/pb_txt_conv/config.descriptor.h"
#include "src/pb_txt_conv/perfettosql.descriptor.h"
#include "src/trace_processor/util/protozero_to_text.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace {

using protos::gen::TraceConfig;
using protos::pbzero::PerfettoSqlStructuredQuery;

std::string TraceConfigPbToTxt(const void* data, size_t size) {
  return trace_processor::protozero_to_text::ProtozeroToText(
      kConfigDescriptor.data(), kConfigDescriptor.size(),
      ".perfetto.protos.TraceConfig",
      protozero::ConstBytes{static_cast<const uint8_t*>(data), size},
      trace_processor::protozero_to_text::kIncludeNewLines);
}

std::string StructuredQueryPbToTxt(const void* data, size_t size) {
  return trace_processor::protozero_to_text::ProtozeroToText(
      kPerfettosqlDescriptor.data(), kPerfettosqlDescriptor.size(),
      ".perfetto.protos.PerfettoSqlStructuredQuery",
      protozero::ConstBytes{static_cast<const uint8_t*>(data), size},
      trace_processor::protozero_to_text::kIncludeNewLines);
}

TEST(PbToTxtTest, EmptyTraceConfig) {
  TraceConfig tc;
  std::vector<uint8_t> data = tc.SerializeAsArray();
  std::string txt = TraceConfigPbToTxt(data.data(), data.size());
  EXPECT_EQ(txt, "");
}

TEST(PbToTxtTest, ValidTraceConfig) {
  TraceConfig tc;
  tc.set_duration_ms(1234);
  tc.set_trace_uuid_lsb(INT64_MAX);
  tc.set_trace_uuid_msb(1234567890124LL);
  auto* buf = tc.add_buffers();
  buf->set_size_kb(4096);
  buf->set_fill_policy(TraceConfig::BufferConfig::RING_BUFFER);
  tc.set_write_into_file(true);

  std::vector<uint8_t> data = tc.SerializeAsArray();
  std::string txt = TraceConfigPbToTxt(data.data(), data.size());
  EXPECT_EQ(txt, R"(buffers {
  size_kb: 4096
  fill_policy: RING_BUFFER
}
duration_ms: 1234
write_into_file: true
trace_uuid_msb: 1234567890124
trace_uuid_lsb: 9223372036854775807)");
}

TEST(PbToTxtTest, EmptyStructuredQuery) {
  protozero::HeapBuffered<PerfettoSqlStructuredQuery> x;
  std::vector<uint8_t> data = x.SerializeAsArray();
  std::string txt = StructuredQueryPbToTxt(data.data(), data.size());
  EXPECT_EQ(txt, "");
}

TEST(PbToTxtTest, ValidStructuredQuery) {
  protozero::HeapBuffered<PerfettoSqlStructuredQuery> x;
  x->set_id("cheese");
  x->add_select_columns()->set_column_name("foo");

  std::vector<uint8_t> data = x.SerializeAsArray();
  std::string txt = StructuredQueryPbToTxt(data.data(), data.size());
  EXPECT_EQ(txt, R"(id: "cheese"
select_columns {
  column_name: "foo"
})");
}

}  // namespace
}  // namespace perfetto
