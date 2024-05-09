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

#include "src/trace_processor/importers/proto/packet_sequence_state_builder.h"

#include <cstring>
#include <string>

#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_common.pbzero.h"
#include "protos/perfetto/trace/track_event/thread_descriptor.pbzero.h"
#include "src/trace_processor/importers/proto/v8_sequence_state.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/interned_message_view.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

using protos::pbzero::InternedData;
using ::testing::Eq;
using ::testing::Ne;
using ::testing::Pointee;
using ::testing::Property;

class BlobEqualsMatcher {
 public:
  template <typename ArgType>
  class MatcherImpl : public ::testing::MatcherInterface<const ArgType&> {
   public:
    explicit MatcherImpl(const TraceBlobView& expected_data)
        : expected_data_(expected_data.copy()) {}
    bool MatchAndExplain(const ArgType& arg,
                         ::testing::MatchResultListener*) const override {
      return expected_data_.size() == arg.size() &&
             memcmp(expected_data_.data(), arg.data(), expected_data_.size()) ==
                 0;
    }
    void DescribeTo(::std ::ostream*) const override {}
    void DescribeNegationTo(::std ::ostream*) const override {}

   private:
    const TraceBlobView expected_data_;
  };

  explicit BlobEqualsMatcher(const TraceBlobView& expected_data)
      : expected_data_(expected_data.copy()) {}

  BlobEqualsMatcher(const BlobEqualsMatcher& o)
      : expected_data_(o.expected_data_.copy()) {}

  template <typename ArgType>
  operator ::testing::Matcher<ArgType>() const {
    return ::testing::Matcher<ArgType>(
        new MatcherImpl<ArgType>(expected_data_));
  }

 private:
  const TraceBlobView expected_data_;
};

BlobEqualsMatcher BlobEq(const TraceBlobView& expected_data) {
  return BlobEqualsMatcher(expected_data);
}

MATCHER_P(Message, matcher, "") {
  return ExplainMatchResult(
      Property("message", &InternedMessageView::message, matcher), arg,
      result_listener);
}

TraceBlobView CreateInternedString(uint64_t iid, const std::string& str) {
  protozero::HeapBuffered<protos::pbzero::InternedString> proto;
  proto->set_iid(iid);
  proto->set_str(str);
  auto data = proto.SerializeAsArray();
  return TraceBlobView(TraceBlob::CopyFrom(data.data(), data.size()));
}

TEST(PacketSequenceStateBuilderTest, FirstStateIsInvalid) {
  TraceProcessorContext context;
  PacketSequenceStateBuilder builder(&context);

  EXPECT_FALSE(builder.current_generation()->IsIncrementalStateValid());
  EXPECT_FALSE(builder.IsIncrementalStateValid());
}

TEST(PacketSequenceStateBuilderTest,
     PacketLossInvalidatesUntilIncrementalStateCleared) {
  TraceProcessorContext context;
  PacketSequenceStateBuilder builder(&context);

  EXPECT_FALSE(builder.IsIncrementalStateValid());
  EXPECT_FALSE(builder.current_generation()->IsIncrementalStateValid());

  builder.OnIncrementalStateCleared();
  EXPECT_TRUE(builder.IsIncrementalStateValid());
  EXPECT_TRUE(builder.current_generation()->IsIncrementalStateValid());

  builder.OnPacketLoss();
  EXPECT_FALSE(builder.IsIncrementalStateValid());
  EXPECT_FALSE(builder.current_generation()->IsIncrementalStateValid());

  builder.UpdateTracePacketDefaults(TraceBlobView());
  EXPECT_FALSE(builder.IsIncrementalStateValid());
  EXPECT_FALSE(builder.current_generation()->IsIncrementalStateValid());

  builder.OnIncrementalStateCleared();
  EXPECT_TRUE(builder.IsIncrementalStateValid());
  EXPECT_TRUE(builder.current_generation()->IsIncrementalStateValid());
}

TEST(PacketSequenceStateBuilderTest, PidAndTidArePermenent) {
  TraceProcessorContext context;
  PacketSequenceStateBuilder builder(&context);
  protozero::HeapBuffered<protos::pbzero::ThreadDescriptor> desc;
  desc->set_pid(1);
  desc->set_tid(2);

  EXPECT_FALSE(builder.current_generation()->pid_and_tid_valid());
  builder.current_generation()->SetThreadDescriptor(
      protos::pbzero::ThreadDescriptor::Decoder(desc.SerializeAsString()));
  EXPECT_TRUE(builder.current_generation()->pid_and_tid_valid());

  builder.OnPacketLoss();
  EXPECT_TRUE(builder.current_generation()->pid_and_tid_valid());

  builder.OnIncrementalStateCleared();
  EXPECT_TRUE(builder.current_generation()->pid_and_tid_valid());

  builder.UpdateTracePacketDefaults(TraceBlobView());
  EXPECT_TRUE(builder.current_generation()->pid_and_tid_valid());
}

TEST(PacketSequenceStateBuilderTest, TrackEventTimes) {
  TraceProcessorContext context;
  PacketSequenceStateBuilder builder(&context);
  protos::pbzero::ThreadDescriptor::Decoder descriptor("");

  EXPECT_FALSE(builder.current_generation()->track_event_timestamps_valid());
  builder.current_generation()->SetThreadDescriptor(descriptor);
  EXPECT_TRUE(builder.current_generation()->track_event_timestamps_valid());

  builder.OnPacketLoss();
  EXPECT_FALSE(builder.current_generation()->track_event_timestamps_valid());
  builder.current_generation()->SetThreadDescriptor(descriptor);
  EXPECT_TRUE(builder.current_generation()->track_event_timestamps_valid());

  builder.OnIncrementalStateCleared();
  EXPECT_TRUE(builder.current_generation()->pid_and_tid_valid());
  builder.OnPacketLoss();
  builder.OnIncrementalStateCleared();
  EXPECT_FALSE(builder.current_generation()->track_event_timestamps_valid());

  builder.UpdateTracePacketDefaults(TraceBlobView());
  EXPECT_FALSE(builder.current_generation()->track_event_timestamps_valid());
}

TEST(PacketSequenceStateBuilderTest, InternedMessages) {
  TraceProcessorContext context;
  context.storage.reset(new TraceStorage());
  PacketSequenceStateBuilder builder(&context);
  static constexpr auto kFieldId = InternedData::kBuildIds.kFieldId;
  TraceBlobView data_1 = CreateInternedString(1, "data_1");
  TraceBlobView data_2 = CreateInternedString(2, "data_2");

  builder.OnIncrementalStateCleared();
  builder.InternMessage(kFieldId, data_1.copy());
  EXPECT_THAT(builder.current_generation()->GetInternedMessageView(kFieldId, 1),
              Message(BlobEq(data_1)));

  builder.OnPacketLoss();
  EXPECT_THAT(builder.current_generation()->GetInternedMessageView(kFieldId, 1),
              Message(BlobEq(data_1)));
  builder.UpdateTracePacketDefaults(TraceBlobView());
  EXPECT_THAT(builder.current_generation()->GetInternedMessageView(kFieldId, 1),
              Message(BlobEq(data_1)));

  auto old_gen = builder.current_generation();
  builder.OnIncrementalStateCleared();
  builder.InternMessage(kFieldId, data_2.copy());

  EXPECT_THAT(old_gen->GetInternedMessageView(kFieldId, 1),
              Message(BlobEq(data_1)));
  EXPECT_THAT(old_gen->GetInternedMessageView(kFieldId, 2), Eq(nullptr));

  EXPECT_THAT(builder.current_generation()->GetInternedMessageView(kFieldId, 1),
              Eq(nullptr));
  EXPECT_THAT(builder.current_generation()->GetInternedMessageView(kFieldId, 2),
              Message(BlobEq(data_2)));
}

TEST(PacketSequenceStateBuilderTest, TracePacketDefaults) {
  TraceProcessorContext context;
  PacketSequenceStateBuilder builder(&context);
  TraceBlobView data_1 = CreateInternedString(1, "data_1");
  TraceBlobView data_2 = CreateInternedString(2, "data_2");

  EXPECT_THAT(builder.current_generation()->GetTracePacketDefaultsView(),
              Eq(nullptr));

  auto prev_gen = builder.current_generation();
  builder.UpdateTracePacketDefaults(data_1.copy());
  EXPECT_THAT(prev_gen->GetTracePacketDefaultsView(), Eq(nullptr));
  EXPECT_THAT(builder.current_generation()->GetTracePacketDefaultsView(),
              Message(BlobEq(data_1)));

  builder.OnPacketLoss();
  EXPECT_THAT(builder.current_generation()->GetTracePacketDefaultsView(),
              Message(BlobEq(data_1)));

  prev_gen = builder.current_generation();
  builder.UpdateTracePacketDefaults(data_2.copy());
  EXPECT_THAT(prev_gen->GetTracePacketDefaultsView(), Message(BlobEq(data_1)));
  EXPECT_THAT(builder.current_generation()->GetTracePacketDefaultsView(),
              Message(BlobEq(data_2)));

  prev_gen = builder.current_generation();
  builder.OnIncrementalStateCleared();
  EXPECT_THAT(prev_gen->GetTracePacketDefaultsView(), Message(BlobEq(data_2)));
  EXPECT_THAT(builder.current_generation()->GetTracePacketDefaultsView(),
              Eq(nullptr));
}

TEST(PacketSequenceStateBuilderTest, CustomState) {
  TraceProcessorContext context;
  PacketSequenceStateBuilder builder(&context);

  builder.OnIncrementalStateCleared();
  auto prev_gen = builder.current_generation();

  builder.OnPacketLoss();
  EXPECT_THAT(builder.current_generation()->GetCustomState<V8SequenceState>(),
              Ne(nullptr));
  EXPECT_THAT(builder.current_generation()->GetCustomState<V8SequenceState>(),
              Eq(prev_gen->GetCustomState<V8SequenceState>()));

  builder.UpdateTracePacketDefaults(TraceBlobView());
  EXPECT_THAT(builder.current_generation()->GetCustomState<V8SequenceState>(),
              Ne(nullptr));
  EXPECT_THAT(builder.current_generation()->GetCustomState<V8SequenceState>(),
              Ne(prev_gen->GetCustomState<V8SequenceState>()));

  prev_gen = builder.current_generation();
  builder.OnIncrementalStateCleared();
  EXPECT_THAT(builder.current_generation()->GetCustomState<V8SequenceState>(),
              Ne(nullptr));
  EXPECT_THAT(builder.current_generation()->GetCustomState<V8SequenceState>(),
              Ne(prev_gen->GetCustomState<V8SequenceState>()));
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
