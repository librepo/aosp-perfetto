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

#include "src/tracing/test/api_test_support.h"

#include "perfetto/base/proc_utils.h"
#include "perfetto/base/time.h"
#include "src/tracing/internal/tracing_muxer_impl.h"

namespace perfetto {
namespace test {

int32_t GetCurrentProcessId() {
  return static_cast<int32_t>(base::GetProcessId());
}

void SetBatchCommitsDuration(uint32_t batch_commits_duration_ms) {
  perfetto::internal::TracingMuxer* internal_muxer =
      perfetto::internal::TracingMuxer::Get();
  auto* muxer_impl = static_cast<internal::TracingMuxerImpl*>(internal_muxer);
  muxer_impl->SetBatchCommitsDurationForTesting(batch_commits_duration_ms);
}

}  // namespace test
}  // namespace perfetto
