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

#include "src/base/test/status_matchers.h"
#include "src/trace_redaction/trace_redaction_integration_fixture.h"
#include "src/trace_redaction/trace_redactor.h"
#include "src/trace_redaction/verify_integrity.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_redaction {

// TODO: With the current sample trace, this test no longer works because there
// is a "buffer stats patch fails". Once there is a sample that is know to be
// valid (no verify errors), this test should be re-enabled and updated to use
// that new trace.
class DISABLED_VerifyIntegrityIntegrationTest
    : public testing::Test,
      public TraceRedactionIntegrationFixure {};

// The trace used in the integration tests should pass the verify primitive.
TEST_F(DISABLED_VerifyIntegrityIntegrationTest, VerifiesValidTrace) {
  trace_redactor()->emplace_collect<VerifyIntegrity>();
  ASSERT_OK(Redact());
}

}  // namespace perfetto::trace_redaction
