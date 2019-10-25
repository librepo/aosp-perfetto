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

#include "perfetto/ext/trace_processor/track_event_to_json.h"

#include "perfetto/base/logging.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace json {
namespace {

class StringOutputWriter : public OutputWriter {
 public:
  StringOutputWriter() { str_.reserve(1024); }
  ~StringOutputWriter() override {}

  util::Status AppendString(const std::string& str) override {
    str_ += str;
    return util::OkStatus();
  }

  std::string TakeStr() { return std::move(str_); }

 private:
  std::string str_;
};

TEST(TrackEventToJsonTest, Basic) {
  Config config;
  TrackEventToJson tetj(config);

  std::vector<TracePacket> packets;
  tetj.ParsePackets(std::move(packets));
  tetj.NotifyEndOfFile();

  StringOutputWriter writer;
  tetj.ExportJson(&writer);

  EXPECT_EQ(writer.TakeStr(), "");
}

}  // namespace
}  // namespace json
}  // namespace trace_processor
}  // namespace perfetto
