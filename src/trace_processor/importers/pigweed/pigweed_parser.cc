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

#include "src/trace_processor/importers/pigweed/pigweed_parser.h"

#include <cstddef>
#include <cstdint>

#include "perfetto/base/logging.h"
#include "perfetto/protozero/field.h"
#include "src/trace_processor/importers/common/async_track_set_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/pigweed/pw_tokenizer/detokenize.h"
#include "src/trace_processor/importers/pigweed/pw_tokenizer/token_database.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto::trace_processor {

constexpr std::string_view kKeyDelimiterStart = "■";
constexpr std::string_view kKeyDelimiterEnd = "♦";
constexpr std::string_view kKeyDomain = "domain";
constexpr std::string_view kKeyFormat = "format";
constexpr std::string_view kModemNamePrefix = "Pixel Modem Events: ";
constexpr std::string_view kModemName = "Pixel Modem Events";

struct PigweedConstBytes {
  const uint8_t* data_;
  size_t size_;

  const uint8_t* begin() const { return data_; }
  const uint8_t* end() const { return data_ + size_; }
  const uint8_t* data() const { return data_; }
  size_t size() const { return size_; }
  uint8_t operator[](size_t i) const { return data_[i]; }
};

// Modem inputs in particular have this key-value encoding. It's not a Pigweed
// thing.
std::map<std::string, std::string> SplitUpModemString(std::string input) {
  std::map<std::string, std::string> result;
  std::size_t key_start = input.find(kKeyDelimiterStart);
  std::size_t key_end = input.find(kKeyDelimiterEnd, key_start);
  while (key_start != std::string::npos && key_end != std::string::npos &&
         key_start + kKeyDelimiterStart.size() < key_end) {
    std::string key =
        input.substr(key_start + kKeyDelimiterStart.size(),
                     key_end - key_start - kKeyDelimiterStart.size());
    std::size_t next_delimiter = input.find(kKeyDelimiterStart, key_end);
    std::size_t value_end =
        next_delimiter == std::string::npos ? input.size() : next_delimiter;
    std::string value =
        input.substr(key_end + kKeyDelimiterEnd.size(),
                     value_end - key_end - kKeyDelimiterEnd.size());

    result.insert({key, value});
    key_start = input.find(kKeyDelimiterStart, key_end);
    key_end = input.find(kKeyDelimiterEnd, key_start);
  }

  return result;
}

PigweedParser::PigweedParser(TraceProcessorContext* context)
    : context_(context) {}

PigweedParser::~PigweedParser() = default;

void PigweedParser::SetDatabase(protozero::ConstBytes blob) {
  detokenizer_ = std::make_unique<pw::tokenizer::Detokenizer>(
      pw::tokenizer::TokenDatabase::Create(
          PigweedConstBytes{blob.data, blob.size}));
}

void PigweedParser::ParseEvent(int64_t ts, protozero::ConstBytes blob) {
  pw::tokenizer::DetokenizedString detokenized_str =
      detokenizer_->Detokenize(PigweedConstBytes{blob.data, blob.size});
  if (!detokenized_str.ok()) {
    return;
  }
  std::string event = detokenized_str.BestString();

  auto map = SplitUpModemString(event);
  auto domain = map.find(std::string(kKeyDomain));
  auto format = map.find(std::string(kKeyFormat));

  std::string track_name = domain == map.end()
                               ? std::string(kModemName)
                               : std::string(kModemNamePrefix) + domain->second;
  std::string slice_name = format == map.end() ? event : format->second;

  StringId track_name_id = context_->storage->InternString(track_name.c_str());
  auto set_id =
      context_->async_track_set_tracker->InternGlobalTrackSet(track_name_id);
  TrackId id = context_->async_track_set_tracker->Begin(set_id, 0);
  StringId slice_name_id = context_->storage->InternString(slice_name.c_str());
  context_->slice_tracker->Begin(ts, id, kNullStringId, slice_name_id);
  context_->slice_tracker->End(ts, id);
  context_->async_track_set_tracker->End(set_id, 0);
}

}  // namespace perfetto::trace_processor
