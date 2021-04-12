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

#include "perfetto/tracing/traced_proto.h"

#include "perfetto/tracing/track_event.h"
#include "protos/perfetto/trace/test_event.gen.h"
#include "protos/perfetto/trace/test_event.pb.h"
#include "protos/perfetto/trace/test_event.pbzero.h"
#include "protos/perfetto/trace/track_event/track_event.gen.h"
#include "protos/perfetto/trace/track_event/track_event.pb.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {

class TracedProtoTest : public ::testing::Test {
 public:
  TracedProtoTest() : context_(track_event_.get(), &incremental_state_) {}

  EventContext& context() { return context_; }

 private:
  protozero::HeapBuffered<protos::pbzero::TrackEvent> track_event_;
  internal::TrackEventIncrementalState incremental_state_;
  EventContext context_;
};

using TestEvent = protos::pbzero::TestEvent;

TEST_F(TracedProtoTest, SingleInt) {
  protozero::HeapBuffered<TestEvent> event;
  WriteIntoTracedProto(
      TracedProto<TestEvent>::FromProto(event.get(), context()),
      TestEvent::kSeqValue, 42u);

  protos::TestEvent result;
  result.ParseFromString(event.SerializeAsString());
  EXPECT_TRUE(result.has_seq_value());
  EXPECT_EQ(result.seq_value(), 42u);
}

TEST_F(TracedProtoTest, RepeatedInt) {
  protozero::HeapBuffered<TestEvent> event;
  WriteIntoTracedProto(
      TracedProto<TestEvent>::FromProto(event.get(), context()),
      TestEvent::kRepeatedInts, std::vector<int>{1, 2, 3});

  protos::TestEvent result;
  result.ParseFromString(event.SerializeAsString());
  EXPECT_THAT(result.repeated_ints(), ::testing::ElementsAre(1, 2, 3));
}

TEST_F(TracedProtoTest, SingleString) {
  protozero::HeapBuffered<TestEvent> event;
  WriteIntoTracedProto(
      TracedProto<TestEvent>::FromProto(event.get(), context()),
      TestEvent::kStr, "foo");

  protos::TestEvent result;
  result.ParseFromString(event.SerializeAsString());
  EXPECT_TRUE(result.has_str());
  EXPECT_EQ(result.str(), "foo");
}

TEST_F(TracedProtoTest, RepeatedString) {
  protozero::HeapBuffered<TestEvent> event;
  WriteIntoTracedProto(
      TracedProto<TestEvent>::FromProto(event.get(), context()),
      TestEvent::kRepeatedStrings, std::vector<std::string>{"foo", "bar"});

  protos::TestEvent result;
  result.ParseFromString(event.SerializeAsString());
  EXPECT_THAT(result.repeated_strings(), ::testing::ElementsAre("foo", "bar"));
}

}  // namespace perfetto
