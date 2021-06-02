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

#include "src/trace_processor/trace_processor_storage_impl.h"

#include "src/base/test/utils.h"
#include "src/trace_processor/importers/proto/metadata_tracker.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

static constexpr char trace_expected_hash[] =
    "00000000-0000-0000-5031-66bee87ed8c0";

class TraceProcessorStorageTest : public ::testing::Test {
 public:
  TraceProcessorStorageTest()
      : tp_storage_(TraceProcessorStorage::CreateInstance(Config())) {}

 protected:
  std::unique_ptr<TraceProcessorStorage> tp_storage_;
};

TEST_F(TraceProcessorStorageTest, TraceParsedInOne) {
  const size_t MAX_SIZE = 1 << 20;
  auto f =
      fopen(base::GetTestDataPath("test/data/cpu_counters.pb").c_str(), "rb");
  std::unique_ptr<uint8_t[]> buf(new uint8_t[MAX_SIZE]);
  auto rsize = fread(reinterpret_cast<char*>(buf.get()), 1, MAX_SIZE, f);

  util::Status status = tp_storage_->Parse(std::move(buf), rsize);
  ASSERT_TRUE(status.ok());

  auto* storage =
      reinterpret_cast<TraceProcessorStorageImpl*>(tp_storage_.get());
  SqlValue uuid_value =
      storage->context()->metadata_tracker->GetMetadataForTesting(
          metadata::trace_uuid);
  EXPECT_STREQ(uuid_value.string_value, trace_expected_hash);
}

TEST_F(TraceProcessorStorageTest, TraceParsedInMultiple) {
  const size_t MAX_SIZE = 1 << 13;
  const size_t CHUNK = 1 << 10;
  auto f =
      fopen(base::GetTestDataPath("test/data/cpu_counters.pb").c_str(), "rb");

  for (size_t i = 0; i + CHUNK < MAX_SIZE; i += CHUNK) {
    std::unique_ptr<uint8_t[]> buf(new uint8_t[CHUNK + 1]);
    size_t rsize = fread(reinterpret_cast<char*>(buf.get()), 1, CHUNK, f);
    if (rsize == 0) {
      break;
    }

    util::Status status = tp_storage_->Parse(std::move(buf), rsize);
    ASSERT_TRUE(status.ok());
  }

  auto* storage =
      reinterpret_cast<TraceProcessorStorageImpl*>(tp_storage_.get());
  SqlValue uuid_value =
      storage->context()->metadata_tracker->GetMetadataForTesting(
          metadata::trace_uuid);
  EXPECT_STREQ(uuid_value.string_value, trace_expected_hash);
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
