/*
 * Copyright (C) 2021 The Android Open Source Project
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

#include "test/gtest_and_gmock.h"

#include "perfetto/ext/base/file_utils.h"
#include "src/base/test/utils.h"
#include "src/protozero/filtering/message_filter.h"

namespace protozero {

namespace {

TEST(MessageFilterTest, LargeTrace25MB) {
  std::string trace_data;
  perfetto::base::ReadFile(
      perfetto::base::GetTestDataPath("test/data/example_android_trace_30s.pb"),
      &trace_data);
  ASSERT_GT(trace_data.size(), 0u);

  std::string filter;
  perfetto::base::ReadFile("/tmp/ff", &filter);
  ASSERT_GT(filter.size(), 0u);

  MessageFilter filt;
  ASSERT_TRUE(filt.Load(reinterpret_cast<const uint8_t*>(filter.data()),
                        filter.size()));
  for (char c : trace_data)
    filt.Push(static_cast<uint8_t>(c));
  filt.Finish();
}

}  // namespace
}  // namespace protozero
