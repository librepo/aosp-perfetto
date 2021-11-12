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

#ifndef INCLUDE_PERFETTO_EXT_BASE_FLAT_HASH_MAP_H_
#define INCLUDE_PERFETTO_EXT_BASE_FLAT_HASH_MAP_H_

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"

#include <algorithm>
#include <functional>

namespace perfetto {
namespace base {

// Open-addressing, non-stable-pointers.
// Has the same performance of a RobinHood hash (without the complications)
// and 2x an unordered map.
// Quadratic probing doesn't seem to make a difference,
// With a 4GB trace (226M strings, 1M unique):
// BM_FlatHashMapTraceStringsInsert  5602692476 ns   5602337122 ns            1 rate=40.4983M/s tot=226.885M uniq=1.17868M
// BM_UnorderedMapTraceStringsInsert 10481459598 ns   10480941252 ns            1 rate=21.6474M/s tot=226.885M uniq=1.17868M
// BM_RobinMapTraceStringsInsert     5735474796 ns   5735316694 ns            1 rate=39.5593M/s tot=226.885M uniq=1.17868M

template <typename Key, typename Value, typename Hasher = std::hash<Key>>
class FlatHashMap {
 public:
  FlatHashMap() { Reset(1024); }
  ~FlatHashMap() = default;

  static constexpr size_t kMaxRatio = 2;

  FlatHashMap(FlatHashMap&&) noexcept = delete;
  FlatHashMap& operator=(FlatHashMap&&) noexcept = delete;
  FlatHashMap(const FlatHashMap&) = delete;
  FlatHashMap& operator=(const FlatHashMap&) = delete;

  bool Insert(const Key& key, Value value) {
    if (PERFETTO_UNLIKELY(size_ * kMaxRatio >= capacity_))
      GrowAndRehash();
    const size_t hash = Hasher{}(key);
    PERFETTO_DCHECK((capacity_ & (capacity_ - 1)) == 0);  // Must be a pow2.
    for (size_t i = 0; i < capacity_; ++i) {
      const size_t idx = probe_slot(hash, i);
      if (!is_present(present_, idx)) {
        set_present(idx);
        keys_[idx] = key;
        values_[idx] = std::move(value);
        // max_probe_length_ = std::max(max_probe_length_, i);
        size_++;
        return true;
      }
      if (keys_[idx] == key)
        return false;
    }  // for (idx)
    // We should never run out of slots.
    PERFETTO_CHECK(false);
  }

  Value* Lookup(const Key& key) {
    const size_t hash = Hasher{}(key);
    PERFETTO_DCHECK((capacity_ & (capacity_ - 1)) == 0);  // Must be a pow2.
    PERFETTO_DCHECK(max_probe_length_ <= capacity_);
    for (size_t i = 0; i < /*max_probe_length_ + 1*/ capacity_; ++i) {
      const size_t idx = probe_slot(hash, i);
      if (!is_present(present_, idx))
        return nullptr;  // We hit an empty slot, the entry can't be past that.
      if (keys_[idx] == key)
        return &values_[idx];
    }  // for (idx)
    return nullptr;
  }

  size_t size() const { return size_; }

 private:
  using BitWord = size_t;

  PERFETTO_NO_INLINE void GrowAndRehash() {
    const size_t old_capacity = capacity_;
    size_t new_capacity;

    // Grow quickly up to 1MB, then chill.
    size_t old_size_mb = old_capacity * (sizeof(Key) + sizeof(Value));
    if (old_size_mb < 1 * 1024 * 1024) {
      new_capacity = old_capacity * 8;
    } else {
      new_capacity = old_capacity * 2;
    }

    // PERFETTO_ELOG("REHASH %zu %zu, mul=%zu sz=%zu (sz=%zu)", old_capacity,
    // new_capacity, new_capacity / old_capacity, size_, old_size_mb);  // DNS
    std::unique_ptr<BitWord[]> old_present(std::move(present_));
    std::unique_ptr<Key[]> old_keys(std::move(keys_));
    std::unique_ptr<Value[]> old_values(std::move(values_));

    Reset(new_capacity);

    for (size_t i = 0; i < old_capacity; ++i) {
      if (is_present(old_present, i))
        Insert(std::move(old_keys[i]), std::move(old_values[i]));
    }
  }

  PERFETTO_NO_INLINE void Reset(size_t n) {
    PERFETTO_DCHECK((n & (n - 1)) == 0);  // Must be a pow2.
    const size_t words = n / sizeof(BitWord);
    present_.reset(new BitWord[words]);
    // memset seems measurably faster than zero-initializing with new X[]().
    memset(present_.get(), 0, sizeof(BitWord) * words);
    keys_.reset(new Key[n]);
    values_.reset(new Value[n]);
    max_probe_length_ = 0;
    capacity_ = n;
    size_ = 0;
  }

  static bool is_present(const std::unique_ptr<BitWord[]>& arr, size_t idx) {
    static constexpr size_t kBitsPerWord = sizeof(BitWord) * 8;
    size_t word = idx / kBitsPerWord;
    BitWord off = idx % kBitsPerWord;
    return (arr[word] >> off) & 1;
  }

  void set_present(size_t idx) {
    static constexpr size_t kBitsPerWord = sizeof(BitWord) * 8;
    size_t word = idx / kBitsPerWord;
    BitWord off = idx % kBitsPerWord;
    PERFETTO_DCHECK(word < capacity_);
    present_[word] |= BitWord(1) << off;
  }

  inline size_t probe_slot(size_t hash, size_t step) {
    return (hash + step) & (capacity_ - 1);
  }

  size_t capacity_ = 0;
  size_t size_ = 0;
  size_t max_probe_length_ = 0;

  // These arrays have always the |capacity_| elements.
  std::unique_ptr<BitWord[]> present_;
  std::unique_ptr<Key[]> keys_;
  std::unique_ptr<Value[]> values_;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FLAT_HASH_MAP_H_
