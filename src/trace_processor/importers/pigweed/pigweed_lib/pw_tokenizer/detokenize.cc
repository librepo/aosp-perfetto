// Copyright 2020 The Pigweed Authors
//
// Licensed under the Apache License, Version 2.0 (the "License"); you may not
// use this file except in compliance with the License. You may obtain a copy of
// the License at
//
//     https://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
// WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the
// License for the specific language governing permissions and limitations under
// the License.

#include "src/trace_processor/importers/pigweed/pigweed_lib/pw_tokenizer/detokenize.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string_view>
#include <vector>

#include "perfetto/ext/base/utils.h"
#include "src/trace_processor/importers/pigweed/pigweed_lib/pw_tokenizer/internal/decode.h"

namespace pw::tokenizer {
namespace {

// Decoding result with the date removed, for sorting.
using DecodingResult = std::pair<DecodedFormatString, uint32_t>;

// Determines if one result is better than the other if collisions occurred.
// Returns true if lhs is preferred over rhs. This logic should match the
// collision resolution logic in detokenize.py.
bool IsBetterResult(const DecodingResult& lhs, const DecodingResult& rhs) {
  // Favor the result for which decoding succeeded.
  if (lhs.first.ok() != rhs.first.ok()) {
    return lhs.first.ok();
  }

  // Favor the result for which all bytes were decoded.
  if ((lhs.first.remaining_bytes() == 0u) !=
      (rhs.first.remaining_bytes() == 0u)) {
    return lhs.first.remaining_bytes() == 0u;
  }

  // Favor the result with fewer decoding errors.
  if (lhs.first.decoding_errors() != rhs.first.decoding_errors()) {
    return lhs.first.decoding_errors() < rhs.first.decoding_errors();
  }

  // Favor the result that successfully decoded the most arguments.
  if (lhs.first.argument_count() != rhs.first.argument_count()) {
    return lhs.first.argument_count() > rhs.first.argument_count();
  }

  // Favor the result that was removed from the database most recently.
  return lhs.second > rhs.second;
}

}  // namespace

DetokenizedString::DetokenizedString(uint32_t token,
                                     const TokenizedStringEntry* begin,
                                     const TokenizedStringEntry* end,
                                     const std::string_view& arguments)
    : token_(token), has_token_(true) {
  std::vector<DecodingResult> results;

  for (const auto* it = begin; it != end; ++it) {
    results.emplace_back(
        it->first.Format(std::string_view(
            reinterpret_cast<const char*>(arguments.data()), arguments.size())),
        it->second);
  }

  std::sort(results.begin(), results.end(), IsBetterResult);

  for (auto& result : results) {
    matches_.push_back(std::move(result.first));
  }
}

std::string DetokenizedString::BestString() const {
  return matches_.empty() ? std::string() : matches_[0].value();
}

Detokenizer::Detokenizer(const TokenDatabase& database) {
  for (const auto& entry : database) {
    database_[entry.token].emplace_back(entry.string, entry.date_removed);
  }
}

DetokenizedString Detokenizer::Detokenize(
    const std::string_view& encoded) const {
  // The token is missing from the encoded data; there is nothing to do.
  if (encoded.empty()) {
    return DetokenizedString();
  }

  uint32_t token;
  size_t size = std::min(sizeof(token), encoded.size());
  memcpy(perfetto::base::AssumeLittleEndian(&token), encoded.data(), size);

  const auto result = database_.find(token);

  return DetokenizedString(
      token, result == database_.end() ? nullptr : &*result->second.begin(),
      result == database_.end() ? nullptr : &*result->second.end(),
      encoded.size() < sizeof(token) ? std::string_view()
                                     : encoded.substr(0, sizeof(token)));
}

}  // namespace pw::tokenizer
