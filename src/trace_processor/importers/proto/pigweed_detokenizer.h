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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_PIGWEED_DETOKENIZER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_PIGWEED_DETOKENIZER_H_

#include <string_view>
#include <unordered_map>
#include <variant>

#include "perfetto/protozero/field.h"

namespace perfetto {
namespace trace_processor {

enum ArgType { kSignedInt, kUnsigned32, kUnsigned64, kFloat };

struct Arg {
  ArgType type;
  std::string format;
  size_t begin;
  size_t end;
};

class FormatString {
 public:
  FormatString() = default;
  FormatString(std::string str_template);

  std::string Template() { return template_; }

  std::vector<Arg> Args() { return args_; }

 private:
  std::string template_;
  std::vector<Arg> args_;
};

class DetokenizedString {
 public:
  explicit DetokenizedString();
  explicit DetokenizedString(
      const uint32_t token,
      FormatString str_template,
      std::vector<std::variant<int64_t, uint64_t, double>> args,
      std::vector<std::string> args_formatted);

  bool Ok();

  std::string Formatted();

  std::string Template() { return format_string_->Template(); }

  uint32_t Token() { return token_; }

  std::vector<std::variant<int64_t, uint64_t, double>> Args() { return args_; }

 private:
  uint32_t token_;
  std::optional<FormatString> format_string_;
  // We don't bother holding 32 bit versions, just promote them.
  std::vector<std::variant<int64_t, uint64_t, double>> args_;
  std::vector<std::string> args_formatted_;
};

class PigweedDetokenizer {
 public:
  explicit PigweedDetokenizer(const protozero::ConstBytes& blob);
  DetokenizedString Detokenize(const protozero::ConstBytes& bytes);

 private:
  std::unordered_map<uint32_t, FormatString> tokens_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_PIGWEED_DETOKENIZER_H_
