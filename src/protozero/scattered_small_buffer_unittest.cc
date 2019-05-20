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

#include "perfetto/protozero/scattered_small_buffer.h"

#include "gtest/gtest.h"
#include "perfetto/protozero/message.h"
#include "perfetto/protozero/scattered_stream_writer.h"

namespace protozero {

namespace {

TEST(ScatteredSmallBuffer, Small) {
  ScatteredSmallBuffer buffer;
  ScatteredStreamWriter writer(&buffer);
  buffer.set_writer(&writer);
  Message message;
  message.Reset(&writer);
  message.AppendVarInt(1, 123);
  message.AppendVarInt(2, 123);
  ContiguousMemoryRange range = buffer.GetWritten();
  EXPECT_EQ(range.size(), 4);
}

}  // namespace
}  // namespace protozero
