/*
 * Copyright (C) 2023 The Android Open Source Project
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

#ifndef SRC_PROTOZERO_FILTERING_STRING_REWRITER_H_
#define SRC_PROTOZERO_FILTERING_STRING_REWRITER_H_

#include <stddef.h>
#include <stdint.h>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace re2 {
class RE2;
}

namespace protozero {

class StringRewriter {
 public:
  enum class Policy {
    kReplace = 1,
    kGlobalReplace = 2,
    kStopOnFullMatch = 3,
    kStopOnPartialMatch = 4,
  };

  StringRewriter();
  ~StringRewriter();

  // Adds a new chain.
  uint32_t AddChain();

  // Adds a new rule to a chain,
  bool AddRule(uint32_t chain_id,
               Policy policy,
               std::string_view pattern,
               std::string rewrite);

  // Rewrites the given string using the chain.
  std::optional<std::string> Rewrite(uint32_t chain, std::string_view);

  // Returns the number of chains.
  size_t chain_count() const { return chains_.size(); }

 private:
  struct Rule {
    Policy policy;
    std::unique_ptr<re2::RE2> pattern;
    std::string rewrite;
  };
  struct Chain {
    std::vector<Rule> rules;
  };

  StringRewriter(const StringRewriter&) = delete;
  StringRewriter& operator=(const StringRewriter&) = delete;

  std::vector<Chain> chains_;
};

}  // namespace protozero

#endif  // SRC_PROTOZERO_FILTERING_STRING_REWRITER_H_
