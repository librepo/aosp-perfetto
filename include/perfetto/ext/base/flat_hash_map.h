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
// Quadratic probing doesn't seem to make a measurable difference.
// With a 4GB trace (226M strings, 1M unique):
// This class:           5613557109 ns    40.4178M insertions/s
// std::unordered_map:  10646624003 ns    21.3105M insertions/s
// tsl::robin_map:       6312701761 ns    35.9411M insertions/s
template <typename Key, typename Value, typename Hasher = std::hash<Key>>
class FlatHashMap {
 public:
  FlatHashMap() { Reset(1024); }
  ~FlatHashMap() = default;

  FlatHashMap(FlatHashMap&& other) noexcept {
    keys_ = std::move(other.keys_);
    values_ = std::move(other.values_);
    partial_hashes_ = std::move(other.partial_hashes_);
    capacity_ = other.capacity_;
    size_ = other.size_;
    max_probe_length_ = other.max_probe_length_;
    other.size_ = other.capacity_ = 0;
    other.max_probe_length_ = other.load_limit_percent_ = 0;
  }

  FlatHashMap& operator=(FlatHashMap&& other) noexcept {
    this->~FlatHashMap();
    new (this) FlatHashMap(std::move(other));
    return *this;
  }

  FlatHashMap(const FlatHashMap&) = delete;
  FlatHashMap& operator=(const FlatHashMap&) = delete;

  bool Insert(Key key, Value value) {
    if (PERFETTO_UNLIKELY(size_ >= load_limit_))
      GrowAndRehash();
    PERFETTO_DCHECK((capacity_ & (capacity_ - 1)) == 0);  // Must be a pow2.
    const size_t hash = Hasher{}(key);
    const uint8_t part_hash = get_partial_hash(hash);
    for (size_t i = 0; i < capacity_; ++i) {
      const size_t idx = probe_slot(hash, i);
      uint8_t& part_hash_idx = partial_hashes_[idx];
      if (part_hash_idx == 0) {
        // We found an empty slot. Insert here.
        keys_[idx] = std::move(key);
        values_[idx] = std::move(value);
        part_hash_idx = part_hash;
        max_probe_length_ = std::max(max_probe_length_, i);
        size_++;
        return true;
      }
      if (part_hash_idx == part_hash && keys_[idx] == key)
        return false;  // The key is already in the map.
    }                  // for (idx)
    // We should never run out of slots.
    PERFETTO_CHECK(false);
  }

  Value* Lookup(const Key& key) {
    const size_t hash = Hasher{}(key);
    const uint8_t part_hash = get_partial_hash(hash);
    PERFETTO_DCHECK((capacity_ & (capacity_ - 1)) == 0);  // Must be a pow2.
    PERFETTO_DCHECK(max_probe_length_ <= capacity_);
    for (size_t i = 0; i < max_probe_length_ + 1; ++i) {
      const size_t idx = probe_slot(hash, i);
      const uint8_t part_hash_idx = partial_hashes_[idx];
      if (part_hash_idx == 0)
        return nullptr;  // We hit an empty slot, the entry can't be past that.
      if (part_hash_idx == part_hash && keys_[idx] == key)
        return &values_[idx];
    }  // for (idx)
    return nullptr;
  }

  size_t size() const { return size_; }
  size_t capacity() const { return capacity_; }
  void set_load_limit_pct(int percent) {
    PERFETTO_CHECK(percent > 0 && percent < 100);
    load_limit_percent_ = percent;
  }

 private:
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
    new_capacity = std::max(new_capacity, size_t(1024));

    // PERFETTO_ELOG("REHASH %zu %zu, mul=%zu sz=%zu (sz=%zu)", old_capacity,
    // new_capacity, new_capacity / old_capacity, size_, old_size_mb);  // DNS
    std::unique_ptr<uint8_t[]> old_part_hashes(std::move(partial_hashes_));
    std::unique_ptr<Key[]> old_keys(std::move(keys_));
    std::unique_ptr<Value[]> old_values(std::move(values_));

    Reset(new_capacity);

    for (size_t i = 0; i < old_capacity; ++i) {
      if (old_part_hashes[i])
        Insert(std::move(old_keys[i]), std::move(old_values[i]));
    }
  }

  PERFETTO_NO_INLINE void Reset(size_t n) {
    PERFETTO_DCHECK((n & (n - 1)) == 0);  // Must be a pow2.

    partial_hashes_.reset(new uint8_t[n]);

    // memset seems marginally but repeatedly measurably faster (1%) than
    // zero-initializing with new uint8_t[n]().
    // Generally the compiler short-circuits a trivial array initializer to
    // a memset call, but it doesn't seem to be happening here for some reason.
    memset(partial_hashes_.get(), 0, sizeof(partial_hashes_[0]) * n);

    // Deliberately not zero-initializing |keys_| and |values_|.
    keys_.reset(new Key[n]);
    values_.reset(new Value[n]);
    max_probe_length_ = 0;
    size_ = 0;
    capacity_ = n;
    load_limit_ = n * static_cast<size_t>(load_limit_percent_) / 100 ;
    load_limit_ = std::min(load_limit_, n - 1);
  }

  inline size_t probe_slot(size_t hash, size_t step) {
    return (hash + step) & (capacity_ - 1);
  }

  static inline uint8_t get_partial_hash(size_t full_hash) {
    uint8_t part_hash = full_hash >> (sizeof(full_hash) * 8 - 8);
    // Ensure the part hash is never 0, we use that as a marker for empty slots.
    part_hash += part_hash == 0;
    PERFETTO_DCHECK(part_hash > 0);
    return part_hash;
  }

  size_t capacity_ = 0;
  size_t size_ = 0;
  size_t max_probe_length_ = 0;
  size_t load_limit_ = 0;        // Updated every time |capacity_| changes.
  int load_limit_percent_ = 50;  // Load factor limit in % of |capacity_|.

  // These arrays have always the |capacity_| elements.
  std::unique_ptr<uint8_t[]> partial_hashes_;
  std::unique_ptr<Key[]> keys_;
  std::unique_ptr<Value[]> values_;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FLAT_HASH_MAP_H_
