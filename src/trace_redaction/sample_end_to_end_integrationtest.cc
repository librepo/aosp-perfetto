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

#include "perfetto/trace_processor/trace_processor.h"
#include "src/base/test/status_matchers.h"
#include "src/trace_processor/util/status_macros.h"
#include "src/trace_redaction/trace_redaction_integration_fixture.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_redaction {

class SampleEndToEndIntegrationTest
    : public testing::Test,
      protected TraceRedactionIntegrationFixure {
 protected:
  void SetUp() override {
    trace_processor::Config config;
    trace_processor_ = trace_processor::TraceProcessor::CreateInstance(config);

    trace_redactor_ = TraceRedactor::CreateInstance();

    // TODO: The sample trace failes the "failed patches" check. To work around
    // that, disable that feature.
    context_.verify_config.verify_failed_patches = false;

    context_.package_name = "com.Unity.com.unity.multiplayer.samples.coop";
  }

  base::Status LoadTrace() {
    auto loaded = LoadRedacted();
    RETURN_IF_ERROR(loaded.status());

    auto buffer = std::make_unique<uint8_t[]>(loaded->size());
    memcpy(buffer.get(), loaded->data(), loaded->size());

    return trace_processor_->Parse(std::move(buffer), loaded->size());
  }

  std::unique_ptr<trace_processor::TraceProcessor> trace_processor_;
};

// After redaction, the only package remaining in the package list should be the
// target package.
TEST_F(SampleEndToEndIntegrationTest, FindsCorrectUid) {
  ASSERT_OK(Redact());
  ASSERT_OK(LoadTrace());

  auto rows = trace_processor_->ExecuteQuery(
      "SELECT uid FROM package_list ORDER BY uid;");

  ASSERT_TRUE(rows.Next());
  ASSERT_EQ(rows.Get(0).AsLong(), 10252);

  ASSERT_FALSE(rows.Next());
  ASSERT_OK(rows.Status());
}

// After redaction, the only processes that should exist are process 0
// (swapper), the target packet, and the synth thread group. However, there
// appear to be a couple other processes, but they are harmless.
TEST_F(SampleEndToEndIntegrationTest, Raw) {
  ASSERT_OK(Redact());
  ASSERT_OK(LoadTrace());

  auto rows = trace_processor_->ExecuteQuery("SELECT * FROM raw LIMIT 5;");

  ASSERT_TRUE(rows.Next());
  ASSERT_TRUE(rows.Next());
}

// After redaction, the only processes that should exist are process 0
// (swapper), the target packet, and the synth thread group. However, there
// appear to be a couple other processes, but they are harmless.
TEST_F(SampleEndToEndIntegrationTest, ModifiesProcessTable) {
  ASSERT_OK(Redact());
  ASSERT_OK(LoadTrace());

  auto rows = trace_processor_->ExecuteQuery(
      "SELECT pid, name FROM process ORDER BY pid;");

  // pid     | name
  // --------+-----------------------------------------------
  // 0       | NULL
  // 1       | NULL
  // 1093    | NULL
  // 7105    | com.Unity.com.unity.multiplayer.samples.coop
  // 4194305 | Other-Processes

  ASSERT_TRUE(rows.Next());
  ASSERT_EQ(rows.Get(0).AsLong(), 0);
  ASSERT_TRUE(rows.Get(1).is_null());

  ASSERT_TRUE(rows.Next());
  ASSERT_EQ(rows.Get(0).AsLong(), 1);
  ASSERT_TRUE(rows.Get(1).is_null());

  ASSERT_TRUE(rows.Next());
  ASSERT_EQ(rows.Get(0).AsLong(), 1093);
  ASSERT_TRUE(rows.Get(1).is_null());

  ASSERT_TRUE(rows.Next());
  ASSERT_EQ(rows.Get(0).AsLong(), 7105);
  ASSERT_EQ(rows.Get(1).AsString(),
            "com.Unity.com.unity.multiplayer.samples.coop");

  ASSERT_TRUE(rows.Next());
  ASSERT_EQ(rows.Get(0).AsLong(), 4194305);
  ASSERT_EQ(rows.Get(1).AsString(), "Other-Processes");

  ASSERT_FALSE(rows.Next());
  ASSERT_OK(rows.Status());
}

TEST_F(SampleEndToEndIntegrationTest, CreatesThreadForEachCPU) {
  ASSERT_OK(Redact());
  ASSERT_OK(LoadTrace());

  // There will be a main thread, so the main thread needs to be excluded.
  auto threads = trace_processor_->ExecuteQuery(
      "SELECT COUNT(tid) FROM thread WHERE NOT is_main_thread AND upid IN "
      "(SELECT upid FROM process WHERE name='Other-Processes');");

  auto cpus = trace_processor_->ExecuteQuery(
      "SELECT COUNT(DISTINCT cpu) FROM cpu_counter_track ORDER BY cpu;");

  ASSERT_TRUE(threads.Next());
  ASSERT_TRUE(cpus.Next());

  auto thread_count = threads.Get(0).AsLong();
  ASSERT_NE(thread_count, 0);

  auto cpu_count = threads.Get(0).AsLong();
  ASSERT_NE(cpu_count, 0);

  ASSERT_EQ(thread_count, cpu_count);

  ASSERT_FALSE(threads.Next());
  ASSERT_FALSE(cpus.Next());

  ASSERT_OK(threads.Status());
  ASSERT_OK(cpus.Status());
}

}  // namespace perfetto::trace_redaction
