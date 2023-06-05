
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

#include "src/protozero/filtering/string_rewriter.h"

#include <re2/re2.h>
#include <memory>
#include <optional>
#include <string_view>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"

namespace protozero {

StringRewriter::StringRewriter() = default;
StringRewriter::~StringRewriter() = default;

uint32_t StringRewriter::AddChain() {
  chains_.emplace_back();
  return static_cast<uint32_t>(chains_.size()) - 1;
}

bool StringRewriter::AddRule(uint32_t chain_idx,
                             Policy policy,
                             std::string_view pattern_str,
                             std::string rewrite) {
  auto pattern = std::make_unique<re2::RE2>(pattern_str);
  if (!pattern->ok()) {
    return false;
  }
  std::string error;
  if (!pattern->CheckRewriteString(rewrite, &error)) {
    PERFETTO_ELOG("TODO %s", error.c_str());
    return false;
  }

  Chain& chain = chains_[chain_idx];
  chain.rules.emplace_back();

  Rule& rule = chain.rules.back();
  rule.pattern = std::move(pattern);
  rule.policy = policy;
  rule.rewrite = std::move(rewrite);
  return true;
}

std::optional<std::string> StringRewriter::Rewrite(uint32_t chain_idx,
                                                   std::string_view in) {
  std::optional<std::string> rewrite;
  std::string_view ptr = in;
  Chain& chain = chains_[chain_idx];
  for (const Rule& rule : chain.rules) {
    bool replace = rule.policy == Policy::kReplace ||
                   rule.policy == Policy::kGlobalReplace;
    if (replace && !rewrite) {
      if (!re2::RE2::PartialMatch(ptr, *rule.pattern)) {
        continue;
      }
      rewrite = ptr;
      ptr = *rewrite;
    }
    switch (rule.policy) {
      case Policy::kReplace:
        re2::RE2::Replace(&*rewrite, *rule.pattern, rule.rewrite);
        break;
      case Policy::kGlobalReplace:
        re2::RE2::GlobalReplace(&*rewrite, *rule.pattern, rule.rewrite);
        break;
      case Policy::kStopOnFullMatch:
        if (re2::RE2::FullMatch(ptr, *rule.pattern)) {
          return rewrite;
        }
        break;
      case Policy::kStopOnPartialMatch:
        if (re2::RE2::PartialMatch(ptr, *rule.pattern)) {
          return rewrite;
        }
        break;
    }
  }
  return rewrite;
}

}  // namespace protozero
