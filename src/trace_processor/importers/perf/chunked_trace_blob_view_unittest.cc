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

#include "src/trace_processor/importers/perf/chunked_trace_blob_view.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_processor::perf_importer {
namespace {

using ::testing::ElementsAreArray;
using ::testing::Eq;
using ::testing::SizeIs;

class SameDataAsMatcher {
 public:
  template <typename ArgType>
  class MatcherImpl : public ::testing ::MatcherInterface<const ArgType&> {
   public:
    explicit MatcherImpl(const TraceBlobView& expected_data)
        : expected_data_(expected_data) {}
    bool MatchAndExplain(const ArgType& arg,
                         ::testing ::MatchResultListener*) const override {
      if (expected_data_.size() != arg.size()) {
        return false;
      }
      return memcmp(expected_data_.data(), arg.data(), expected_data_.size()) ==
             0;
    }
    void DescribeTo(::std ::ostream*) const override {}
    void DescribeNegationTo(::std ::ostream*) const override {}

   private:
    const TraceBlobView& expected_data_;
  };

  explicit SameDataAsMatcher(const TraceBlobView& expected_data)
      : expected_data_(expected_data) {}

  template <typename ArgType>
  operator ::testing::Matcher<ArgType>() const {
    return ::testing::Matcher<ArgType>(
        new MatcherImpl<ArgType>(expected_data_));
  }

 private:
  const TraceBlobView& expected_data_;
};

SameDataAsMatcher SameDataAs(const TraceBlobView& expected_data) {
  return SameDataAsMatcher(expected_data);
}

TraceBlobView CreateExpectedData(size_t expected_size) {
  TraceBlob tb = TraceBlob::Allocate(expected_size);
  for (size_t i = 0; i < expected_size; ++i) {
    tb.data()[i] = static_cast<uint8_t>(i);
  }
  return TraceBlobView(std::move(tb));
}

std::vector<TraceBlobView> Slice(const TraceBlobView& blob, size_t chunk_size) {
  std::vector<TraceBlobView> chunks;
  size_t size = blob.size();
  for (size_t off = 0; size != 0;) {
    chunk_size = std::min(chunk_size, size);
    chunks.push_back(blob.slice_off(off, chunk_size));
    size -= chunk_size;
    off += chunk_size;
  }
  return chunks;
}

ChunkedTraceBlobView CreateChunkedBuffer(
    const std::vector<TraceBlobView>& chunks) {
  ChunkedTraceBlobView chunked_buffer;
  for (const auto& chunk : chunks) {
    chunked_buffer.PushBack(chunk.copy());
  }
  return chunked_buffer;
}

TEST(ChunkedTraceBlobView, ContiguousAccessAtOffset) {
  constexpr size_t kExpectedSize = 256;
  constexpr size_t kChunkSize = kExpectedSize / 4;
  TraceBlobView expected_data = CreateExpectedData(kExpectedSize);
  ChunkedTraceBlobView chunked_buffer =
      CreateChunkedBuffer(Slice(expected_data, kChunkSize));

  ASSERT_THAT(chunked_buffer.length(), Eq(kExpectedSize));
  std::vector<uint8_t> buffer;

  for (size_t off = 0; off <= kExpectedSize; ++off) {
    auto expected = expected_data.slice_off(off, kExpectedSize - off);
    TraceBlobView tbv = chunked_buffer.FlatSliceOff(off, expected.size());
    EXPECT_THAT(tbv, SameDataAs(expected));
  }
}

TEST(ChunkedTraceBlobView, NoCopyIfDataIsContiguous) {
  constexpr size_t kExpectedSize = 256;
  constexpr size_t kChunkSize = kExpectedSize / 4;
  std::vector<TraceBlobView> chunks =
      Slice(CreateExpectedData(kExpectedSize), kChunkSize);
  ChunkedTraceBlobView chunked_buffer = CreateChunkedBuffer(chunks);

  for (size_t i = 0; i < chunks.size(); ++i) {
    for (size_t off = 0; off < kChunkSize; ++off) {
      const size_t expected_size = kChunkSize - off;
      EXPECT_THAT(
          chunked_buffer.FlatSliceOff(i * kChunkSize + off, expected_size)
              .data(),
          Eq(chunks[i].data() + off));
    }
  }
}

TEST(ChunkedTraceBlobView, PopRemovesData) {
  size_t expected_size = 256;
  const size_t kChunkSize = expected_size / 4;
  TraceBlobView expected_data = CreateExpectedData(expected_size);
  ChunkedTraceBlobView chunked_buffer =
      CreateChunkedBuffer(Slice(expected_data, kChunkSize));

  EXPECT_THAT(chunked_buffer.length(), Eq(expected_size));

  --expected_size;
  chunked_buffer.PopFrontBytes(1);
  EXPECT_THAT(chunked_buffer.length(), Eq(expected_size));
  EXPECT_THAT(chunked_buffer.FlatSliceOff(0, expected_size),
              SameDataAs(expected_data.slice_off(
                  expected_data.size() - expected_size, expected_size)));

  expected_size -= kChunkSize;
  chunked_buffer.PopFrontBytes(kChunkSize);
  EXPECT_THAT(chunked_buffer.length(), Eq(expected_size));
  EXPECT_THAT(chunked_buffer.FlatSliceOff(0, expected_size),
              SameDataAs(expected_data.slice_off(
                  expected_data.size() - expected_size, expected_size)));
}

}  // namespace
}  // namespace perfetto::trace_processor::perf_importer
