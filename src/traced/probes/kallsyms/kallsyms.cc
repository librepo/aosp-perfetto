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

#include "src/traced/probes/kallsyms/kallsyms.h"

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/protozero/proto_utils.h"

#include <inttypes.h>
#include <stdio.h>

#include <algorithm>
#include <functional>
#include <map>
#include <utility>

namespace perfetto {

namespace {

using TokenId = Kallsyms::Tokens::TokenId;

void ForEachSym(std::function<void(uint64_t, const char*)> fn) {
  base::ScopedFstream f(fopen("/tmp/ksyms", "r"));
  PERFETTO_CHECK(f);
  char line[512];
  while (fgets(line, sizeof(line), *f)) {
    uint64_t sym_addr = 0;
    char sym_type = '\0';
    char sym_name[128];
    sscanf(line, "%" SCNx64 "\t%c\t%s", &sym_addr, &sym_type, sym_name);
    if ((sym_type != 't' && sym_type != 'T') || strstr(sym_name, ".cfi") ||
        sym_name[0] == '$') {
      continue;
    }
    fn(sym_addr, sym_name);
  }
}

void Tokenize(const char* name, std::function<void(base::StringView)> fn) {
  const char* token = name;
  for (const char* c = name;; c++) {
    if (*c != '_' && *c != '\0')
      continue;
    // (token, len) contains the current token.
    size_t len = static_cast<size_t>(reinterpret_cast<ptrdiff_t>(c - token));
    fn(base::StringView(token, len));
    if (*c == '\0')
      break;
    token = ++c;
  }
}

}  // namespace

TokenId Kallsyms::Tokens::Add(base::StringView token) {
  PERFETTO_CHECK(token.size() > 0);
  TokenId id = num_tokens_++;

  if (id % kIndexBatch == 0)
    index_.emplace_back(buf_.size());

  for (size_t i = 0; i < token.size(); i++)
    buf_.emplace_back((token.at(i) & 0x7f) | (i == 0 ? 0x80 : 0));

  return id;
};

base::StringView Kallsyms::Tokens::Lookup(TokenId id) {
  size_t index_off = id / kIndexBatch;
  PERFETTO_CHECK(index_off < index_.size());
  TokenId cur_id = static_cast<TokenId>(index_off * kIndexBatch);
  uint32_t off = index_[index_off];
  PERFETTO_DCHECK(off < buf_.size());
  PERFETTO_DCHECK(off == 0 || buf_[off - 1] & 0x80);
  uint32_t begin = off;
  const size_t buf_size = buf_.size();
  for (;;) {
    if (off < buf_size && (buf_[off] & 0x80) == 0) {
      off++;
      continue;
    }
    uint32_t end = off;
    if (cur_id == id)
      return base::StringView(&buf_[begin], end - begin);
    if (off == buf_size)
      return base::StringView();
    ++off;
    ++cur_id;
  }
}

void Kallsyms::Parse() {
  using TokenHash = uint32_t;
  std::map<TokenHash, TokenId> token_dict;
  std::vector<TokenId> all_tokens;
  std::map<uint64_t, std::pair<uint32_t, uint32_t>> addrs;

  perfetto::ForEachSym([&](uint64_t addr, const char* sym) {
    uint32_t start_off = 0;  // Offset in |all_tokens|.
    uint32_t end_off = 0;    // Offset in |all_tokens|.
    bool first_token = true;
    Tokenize(sym, [&](base::StringView token) {
      if (!token.size())
        return;
      TokenHash th = static_cast<TokenHash>(token.Hash());
      TokenId id;
      auto iter = token_dict.find(th);
      if (iter == token_dict.end()) {
        id = tokens_.Add(token);
        token_dict.emplace(th, id);
      } else {
        id = iter->second;
      }

      all_tokens.emplace_back(id);
      if (first_token) {
        start_off = static_cast<uint32_t>(all_tokens.size() - 1);
        first_token = false;
      } else {
        end_off = static_cast<uint32_t>(all_tokens.size());
      }
    });
    addrs[addr] = std::make_pair(start_off, end_off);
  });
  buf_.reserve(1024 * 1024);

  uint32_t last_addr = 0;
  for (const auto& kv : addrs) {
    uint32_t addr;
    if (base_addr_ == 0) {
      base_addr_ = kv.first;
      addr = 0;
    } else {
      addr = static_cast<uint32_t>(kv.first - base_addr_);
    }

    uint32_t delta_addr = addr - last_addr;
    last_addr = addr;
    uint32_t start_off = kv.second.first;
    uint32_t end_off = kv.second.second;

    uint32_t size_before = static_cast<uint32_t>(buf_.size());

    size_t sym_num = num_syms_++;
    if (sym_num % 128 == 0) {
      index_.emplace_back(std::make_pair(addr, size_before));
    }

    buf_.resize(size_before + 4096);
    uint8_t* wptr = &buf_[size_before];

    auto append_varint = [&wptr](uint32_t value) {
      while (value >= 0x80) {
        *wptr++ = static_cast<uint8_t>(value) | 0x80;
        value >>= 7;
      }
      *wptr++ = static_cast<uint8_t>(value);
    };

    append_varint(delta_addr);
    for (uint32_t off = start_off; off < end_off; off++) {
      PERFETTO_DCHECK(off < all_tokens.size());
      TokenId id = all_tokens[off];
      append_varint(id);
    }
    append_varint(0);
    size_t written = static_cast<size_t>(wptr - &buf_[size_before]);
    buf_.resize(size_before + written);
  }  // for (addrs)
  buf_.shrink_to_fit();
  PERFETTO_LOG("Wrote %zu symbols. %zu + %zu bytes", num_syms_, buf_.size(),
               tokens_.size_bytes());
}

std::string Kallsyms::Lookup(uint64_t sym_addr) {
  if (index_.empty())
    return "";
  const uint32_t sym_rel_addr = static_cast<uint32_t>(sym_addr - base_addr_);
  auto it = std::upper_bound(index_.cbegin(), index_.cend(),
                             std::make_pair(sym_rel_addr, 0u));
  if (it != index_.begin())
    --it;

  uint32_t idx_addr = it->first;
  uint32_t off = it->second;
  bool parsing_addr = true;
  uint32_t addr = 0;
  std::string sym_name;
  sym_name.reserve(128);
  bool skip = false;
  for (;;) {
    uint64_t v = 0;
    protozero::proto_utils::ParseVarInt(&buf_[off], &buf_[off] + 10, &v);
    // TODO check res;
    if (parsing_addr) {
      if (idx_addr) {
        addr = idx_addr;
        idx_addr = 0;
      } else {
        addr += v;
      }
      skip = addr != sym_rel_addr;
      parsing_addr = false;
      if (addr > sym_rel_addr) {
        if (!sym_name.empty())
          sym_name.pop_back();
        return sym_name;
      }
    } else if (!skip) {
      auto id = static_cast<TokenId>(v);
      base::StringView token = tokens_.Lookup(id);
      for (size_t i = 0; i < token.size(); i++) {
        sym_name.push_back(token.at(i) & 0x7f);
      }
      sym_name.push_back('_');
    }
  }
}

}  // namespace perfetto

int main() {
  perfetto::Kallsyms k;
  k.Parse();
  PERFETTO_LOG("%s", k.Lookup(0xffffff8f77683a00ull).c_str());
}
