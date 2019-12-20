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

#ifndef SRC_TRACED_PROBES_KALLSYMS_KALLSYMS_H_
#define SRC_TRACED_PROBES_KALLSYMS_KALLSYMS_H_

#include <stdint.h>
#include <array>
#include <forward_list>
#include <vector>

#include "perfetto/ext/base/string_view.h"

namespace perfetto {

namespace base {
class StringView;
}

class Kallsyms {
 public:
  void Parse(const char* kallsyms_path);
  std::string Lookup(uint64_t addr);

  class Tokens {
   public:
    using TokenId = uint32_t;
    Tokens();
    ~Tokens();
    TokenId Add(const std::string&);
    base::StringView Lookup(TokenId);
    size_t size_bytes() const { return buf_.size(); }

   private:
    static constexpr size_t kIndexBatch = 4;  // Todo put back to 128
    std::vector<char> buf_;
    std::vector<uint32_t> index_;
    TokenId num_tokens_ = 0;
  };

 private:
  Tokens tokens_;
  std::vector<uint8_t> buf_;
  std::vector<std::pair<uint32_t /*rel_addr*/, uint32_t /*offset*/>> index_;
  uint64_t base_addr_ = 0;
  size_t num_syms_ = 0;
};

}  // namespace perfetto

// String pool: 670 KB
// nodes: 208000 * 8 = 1.6 MB

// Lookup: 208000 * (4 + 4) = 1.6 MB

#endif  // SRC_TRACED_PROBES_KALLSYMS_KALLSYMS_H_
