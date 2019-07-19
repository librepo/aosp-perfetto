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

#ifndef SRC_TRACE_PROCESSOR_FRAME_EVENT_PARSER_H_
#define SRC_TRACE_PROCESSOR_FRAME_EVENT_PARSER_H_

#include <unordered_map>

#include "src/trace_processor/trace_storage.h"
#include "perfetto/protozero/field.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class FrameEventParser {
 public:
  using ConstBytes = protozero::ConstBytes;
  explicit FrameEventParser(TraceProcessorContext*);
  ~FrameEventParser() = default;

  void ParseFrameEvent(int64_t timestamp, ConstBytes);

 private:
  TraceProcessorContext* context_;
  const StringId acquire_buffer_id_;
  const StringId latch_buffer_id_;
  const StringId composition_buffer_id_;
  const StringId post_buffer_id_;
  const StringId present_buffer_id_;
  const StringId client_target_buffer_id_;
  const StringId release_buffer_id_;
  const StringId frame_number_key_id_;

  std::unordered_map<std::string, const StringId> layer_ids_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_FRAME_EVENT_PARSER_H_
