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

#ifndef SRC_PROTOZERO_FILTERING_MESSAGE_FILTER_H_
#define SRC_PROTOZERO_FILTERING_MESSAGE_FILTER_H_

#include <stdint.h>

#include <unordered_map>

#include "perfetto/protozero/proto_utils.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/protozero/scattered_stream_writer.h"
#include "src/protozero/filtering/filter_bytecode_parser.h"
#include "src/protozero/filtering/message_tokenizer.h"

namespace protozero {

class MessageFilter {
 public:
  MessageFilter();
  ~MessageFilter();

  struct OutputSlice {
    OutputSlice(std::unique_ptr<uint8_t[]> d, size_t s)
        : data(std::move(d)), size(s) {}
    std::unique_ptr<uint8_t[]> data;
    size_t size;  // Note: |data| is actually >= size. But it doesn't matter.
  };

  // Loads the filter bytecode that will be used to filter any subsequent
  // message. Must be called before the first call to Push().
  // |filter_data| must point to a byte buffer for a proto-encoded ProtoFilter
  // message (see proto_filter.proto).
  bool LoadFilterBytecode(const void* filter_data, size_t len);

  void Update(const void* data, size_t len);

  std::vector<OutputSlice> Finish();

  void enable_field_usage_tracking(bool x) { track_field_usage_ = x; }
  const std::unordered_map<std::string, int32_t>& field_usage() const {
    return field_usage_;
  }

 private:
  // This is called by Update().
  // Inlining allows the compiler turn the per-byte call/return into a for loop,
  // while, at the same time, keeping the code easy to read and reason about.
  // It gives a 20-25% speedup (265ms vs 215ms for a 25MB trace).
  void Push(uint8_t octet) PERFETTO_ALWAYS_INLINE;

  void IncrementCurrentFieldUsage(uint32_t field_id,
                                  bool allowed) PERFETTO_NO_INLINE;

  struct StackState {
    uint32_t in_bytes = 0;
    uint32_t in_bytes_limit = 0;
    uint32_t eat_next_bytes = 0;
    uint64_t out_bytes_written_at_start = 0;

    uint32_t field_id = 0;
    uint32_t msg_index = 0;
    uint8_t* size_field = nullptr;
    uint32_t size_field_len = 0;
    bool passthrough_next_bytes = false;
  };

  FilterBytecodeParser filter_;
  ScatteredHeapBuffer out_buf_;
  ScatteredStreamWriter out_;

  MessageTokenizer tokenizer_;
  std::vector<StackState> stack_;

  bool track_field_usage_ = false;
  std::unordered_map<std::string, int32_t> field_usage_;
};

}  // namespace protozero

#endif  // SRC_PROTOZERO_FILTERING_MESSAGE_FILTER_H_
