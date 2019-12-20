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

template <typename Callback /* function<void(uint64_t, const char*)> */>
void ForEachSym(const char* kallsyms_path, Callback fn) {
  base::ScopedFstream f(fopen(kallsyms_path, "r"));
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

template <typename Callback /* function<void(base::StringView)> */>
void Tokenize(const char* name, Callback fn) {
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

Kallsyms::Tokens::Tokens() {
  // Insert a null token as id 0.
  char null_tok = 0;
  Add(std::string(&null_tok, 1));
}

Kallsyms::Tokens::~Tokens() = default;

TokenId Kallsyms::Tokens::Add(const std::string& token) {
  const size_t token_size = token.size();
  if (token_size == 0)
    return 0;
  TokenId id = num_tokens_++;

  const size_t buf_size_before_insertion = buf_.size();
  if (id % kIndexBatch == 0) {
    // PERFETTO_LOG("id: %u, IDX[%zu] : %zu : [%zu] %s", id, index_.size(),
    // buf_.size(), token_size, token.ToStdString().c_str());  // DNS
    index_.emplace_back(buf_size_before_insertion);
  }
  for (size_t i = 0; i < token_size - 1; i++)
    buf_.emplace_back(token.at(i) & 0x7f);
  buf_.emplace_back(token.at(token_size - 1) | 0x80);
  return id;
};

base::StringView Kallsyms::Tokens::Lookup(TokenId id) {
  if (id == 0 || id > num_tokens_)
    return base::StringView();
  size_t index_off = id / kIndexBatch;
  PERFETTO_DCHECK(index_off < index_.size());
  TokenId cur_id = static_cast<TokenId>(index_off * kIndexBatch);
  uint32_t begin = index_[index_off];
  PERFETTO_DCHECK(begin == 0 || buf_[begin - 1] & 0x80);
  const size_t buf_size = buf_.size();
  for (uint32_t off = begin;; ++off) {
    PERFETTO_DCHECK(off < buf_size);
    // Advance |off| until we reach the end of the token.
    if ((buf_[off] & 0x80) == 0)
      continue;
    // PERFETTO_LOG("?%u off=%u, cur_id=%u, begin=%u", id, off, cur_id, begin);
    // // DNS

    if (cur_id == id) {
      return base::StringView(&buf_[begin], 1 + off - begin);
    }
    if (off == buf_size)
      return base::StringView();
    ++cur_id;
    begin = off + 1;
  }
}

void Kallsyms::Parse(const char* kallsyms_path) {
  using TokenHash = uint32_t;
  using SymAddr = uint64_t;

  struct TokenInfo {
    uint32_t count = 0;
    TokenId id = 0;
    std::string token;
  };

  // Note if changing the container: the code below relies on TokenInfo*
  // pointers to be stable.
  std::map<TokenHash, TokenInfo> tokens;

  // Keep the (ordered) list of tokens for each symbol.
  std::multimap<SymAddr, TokenInfo*> symbols;

  ForEachSym(kallsyms_path, [&](SymAddr addr, const char* sym) {
    // Split each symbol name in tokens, using '_' as a separator (so that
    // "foo_bar" -> ["foo", "bar"]). For each token hash:
    // 1. Keep track of the frequency of each token.
    // 2. Kee track of the list of token hashes for each symbol.
    // This assumes non-colliding hashes.
    Tokenize(sym, [&tokens, &symbols, addr](base::StringView token) {
      if (!token.size())
        return;  // TODO check this
      TokenHash th = static_cast<TokenHash>(token.Hash());
      TokenInfo* tinfo = &tokens[th];
      if (tinfo->count++ == 0)
        tinfo->token = token.ToStdString();
      symbols.emplace(addr, tinfo);
    });
  });

  // At this point we have broken down each symbol into a set of token hashes.
  // Now generate the token ids, putting high freq tokens first, so they use
  // only one byte to varint encode.

  std::vector<TokenInfo*> tokens_by_freq;
  tokens_by_freq.reserve(tokens.size());
  for (auto& kv : tokens)
    tokens_by_freq.emplace_back(&kv.second);
  auto comparer = [](TokenInfo* a, TokenInfo* b) {
    PERFETTO_DCHECK(a && b);
    return b->count < a->count;
  };
  std::sort(tokens_by_freq.begin(), tokens_by_freq.end(), comparer);
  for (TokenInfo* tinfo : tokens_by_freq) {
    tinfo->id = tokens_.Add(tinfo->token);
  }
  tokens_by_freq.clear();

  buf_.resize(2 * 1024 * 1024);  // Based on real-word observations.
  base_addr_ = symbols.empty() ? 0 : symbols.begin()->first;
  SymAddr prev_sym_addr = base_addr_;
  uint8_t* wptr = buf_.data();

  for (auto it = symbols.begin(); it != symbols.end();) {
    const SymAddr sym_addr = it->first;

    // Find the iterator to the first token of the next symbol (or the end).
    auto sym_start = it;
    auto sym_end = it;
    while (sym_end != symbols.end() && sym_end->first == sym_addr)
      ++sym_end;

    // The range [sym_start, sym_end) has all the tokens for the current symbol.
    uint32_t size_before = static_cast<uint32_t>(wptr - buf_.data());

    // Make sure there is enough headroom to write the symbol.
    if (buf_.size() - size_before < 1024) {
      buf_.resize(buf_.size() + 32768);
      wptr = buf_.data();
    }

    uint32_t sym_rel_addr = static_cast<uint32_t>(sym_addr - base_addr_);
    const size_t sym_num = num_syms_++;
    if (sym_num % 128 == 0)
      index_.emplace_back(std::make_pair(sym_rel_addr, size_before));
    PERFETTO_DCHECK(sym_addr >= prev_sym_addr);
    uint32_t delta = static_cast<uint32_t>(sym_addr - prev_sym_addr);
    wptr = protozero::proto_utils::WriteVarInt(delta, wptr);
    // Append all the token ids.
    for (it = sym_start; it != sym_end; ++it) {
      PERFETTO_DCHECK(it->first == sym_addr);
      TokenId token_id = it->second->id;
      wptr = protozero::proto_utils::WriteVarInt(token_id, wptr);
    }
    wptr = protozero::proto_utils::WriteVarInt(0, wptr);
    prev_sym_addr = sym_addr;
  }  // for (symbols)

  buf_.resize(static_cast<size_t>(wptr - buf_.data()));
  buf_.shrink_to_fit();

  // DNS below.
  PERFETTO_DLOG("Wrote %zu symbols. %zu + %zu bytes", num_syms_, buf_.size(),
                tokens_.size_bytes());
  // for (const auto& kv : index_) {
  // PERFETTO_LOG("%x : %d", kv.first, kv.second);
  // }
}

std::string Kallsyms::Lookup(uint64_t sym_addr) {
  if (index_.empty())
    return "";
  PERFETTO_DCHECK(sym_addr >= base_addr_);
  const uint32_t sym_rel_addr = static_cast<uint32_t>(sym_addr - base_addr_);
  auto it = std::upper_bound(index_.cbegin(), index_.cend(),
                             std::make_pair(sym_rel_addr, 0u));
  if (it != index_.cbegin())
    --it;

  uint32_t idx_addr = it->first;
  uint32_t off = it->second;
  const uint8_t* rdptr = &buf_[off];
  const uint8_t* const buf_end = &buf_[buf_.size()];

  PERFETTO_DLOG("Lookup %x, iter: %x", sym_rel_addr, idx_addr);

  bool parsing_addr = true;
  std::string sym_name;
  sym_name.reserve(128);
  bool skip = false;
  uint32_t addr = idx_addr;
  bool is_first_addr = true;
  for (;;) {
    uint64_t v = 0;
    const auto* old = rdptr;
    rdptr = protozero::proto_utils::ParseVarInt(rdptr, buf_end, &v);
    if (rdptr == old)
      break;
    if (parsing_addr) {
      addr += is_first_addr ? 0 : static_cast<uint32_t>(v);
      is_first_addr = false;
      skip = addr != sym_rel_addr;
      parsing_addr = false;
      PERFETTO_DLOG("? %x <> %x, skip: %d", addr, sym_rel_addr, skip);  // DNS.
      if (addr > sym_rel_addr)
        break;
    } else if (v == 0) {
      parsing_addr = true;
      continue;
    } else if (!skip) {
      auto id = static_cast<TokenId>(v);
      base::StringView token = tokens_.Lookup(id);
      if (sym_name.size())
        sym_name.push_back('_');
      for (size_t i = 0; i < token.size(); i++) {
        sym_name.push_back(token.at(i) & 0x7f);
      }
    }
  }
  return sym_name;
}

}  // namespace perfetto
