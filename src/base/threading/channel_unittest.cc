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

#include "perfetto/ext/base/threading/channel.h"

#include "perfetto/ext/base/threading/channel_read.h"
#include "perfetto/ext/base/optional.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace base {
namespace {

using IntResult = Channel<int>::ReadResult;

class ChannelUnittest : public ::testing::Test {
 protected:
  base::FlatSet<base::PlatformHandle> interested_;
  base::FlatSet<base::PlatformHandle> ready_;
  PollContext ctx_{&interested_, &ready_};
};

TEST_F(ChannelUnittest, Smoke) {
  Channel<int> channel(16);
  ASSERT_EQ(channel.Read(), IntResult(base::nullopt, false));
  ASSERT_TRUE(channel.Write(100));
  channel.Close();

  ASSERT_EQ(channel.Read(), IntResult(100, true));
  ASSERT_EQ(channel.Read(), IntResult(base::nullopt, true));
}

TEST_F(ChannelUnittest, ReadStream) {
  Channel<int> channel(1);
  Stream<int> read_stream = ReadChannelStream(&channel);
  ASSERT_TRUE(read_stream.PollNext(ctx_).IsPending());
  ASSERT_TRUE(channel.Write(100));
  ASSERT_EQ(read_stream.PollNext(ctx_).item(), 100);
  channel.Close();
  ASSERT_TRUE(read_stream.PollNext(ctx_).IsDone());
}

}  // namespace
}  // namespace base
}  // namespace perfetto
