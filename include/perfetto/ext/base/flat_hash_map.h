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
#include "perfetto/ext/base/utils.h"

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

using std::hash;

template <typename Key, typename Value, typename Hasher = hash<Key>>
class FlatHashMap {
 public:
  FlatHashMap() = default;
  ~FlatHashMap() { Clear(); }

  FlatHashMap(FlatHashMap&& other) noexcept {
    storage_ = std::move(other.storage_);
    capacity_ = other.capacity_;
    size_ = other.size_;
    size_plus_tombstones_ = other.size_plus_tombstones_;
    max_probe_length_ = other.max_probe_length_;
    other.size_ = other.size_plus_tombstones_ = other.capacity_ = 0;
    other.max_probe_length_ = other.load_limit_percent_ = other.load_limit_ = 0;
  }

  FlatHashMap& operator=(FlatHashMap&& other) noexcept {
    this->~FlatHashMap();
    new (this) FlatHashMap(std::move(other));
    return *this;
  }

  FlatHashMap(const FlatHashMap&) = delete;
  FlatHashMap& operator=(const FlatHashMap&) = delete;

  bool Insert(Key key, Value value) {
    if (PERFETTO_UNLIKELY(size_plus_tombstones_ >= load_limit_))
      GrowAndRehash();
    PERFETTO_DCHECK((capacity_ & (capacity_ - 1)) == 0);  // Must be a pow2.
    const size_t key_hash = Hasher{}(key);
    const uint8_t tag = hash_to_tag(key_hash);
    for (size_t i = 0; i < capacity_; ++i) {
      const size_t idx = probe_slot(key_hash, i);
      uint8_t* tag_idx = get_tag(idx);
      if (*tag_idx == kFreeSlot || *tag_idx == kTombstone) {
        // We found an empty slot. Insert here.
        new (get_key(idx)) Key(std::move(key));
        new (get_value(idx)) Value(std::move(value));
        *tag_idx = tag;
        max_probe_length_ = std::max(max_probe_length_, i);
        size_++;
        size_plus_tombstones_++;
        return true;
      }
      if (*tag_idx == tag && *get_key(idx) == key) {
        return false;  // The key is already in the map.
      }
    }  // for (idx)
    // We should never run out of slots.
    PERFETTO_CHECK(false);
  }

  Value* Find(const Key& key) {
    const size_t idx = FindInternal(key);
    if (idx == kNotFound)
      return nullptr;
    return get_value(idx);
  }

  bool Erase(const Key& key) {
    size_t idx = FindInternal(key);
    if (idx == kNotFound)
      return false;
    EraseInternal(idx);
    return true;
  }

  void Clear() {
    for (size_t i = 0; i < capacity_; ++i) {
      const uint8_t tag = *get_tag(i);
      if (tag != kFreeSlot && tag != kTombstone)
        EraseInternal(i);
    }
  }

  size_t size() const { return size_; }
  size_t capacity() const { return capacity_; }
  void set_load_limit_pct(int percent) {
    PERFETTO_CHECK(percent > 0 && percent <= 100);
    load_limit_percent_ = percent;
  }

 private:
  enum ReservedTags : uint8_t { kFreeSlot = 0, kTombstone = 1 };
  static constexpr size_t kNotFound = std::numeric_limits<size_t>::max();

  size_t FindInternal(const Key& key) {
    const size_t key_hash = Hasher{}(key);
    const uint8_t tag = hash_to_tag(key_hash);
    PERFETTO_DCHECK((capacity_ & (capacity_ - 1)) == 0);  // Must be a pow2.
    PERFETTO_DCHECK(max_probe_length_ <= capacity_);
    for (size_t i = 0; i < max_probe_length_ + 1; ++i) {
      const size_t idx = probe_slot(key_hash, i);
      uint8_t* tag_idx = get_tag(idx);
      if (*tag_idx == kFreeSlot)
        return kNotFound;
      // No need for an if (kTombstone) continue, as get_tag() never returns
      // kTombstone, so the tag-check below cannot possibly match.
      if (*tag_idx == tag && *get_key(idx) == key) {
        PERFETTO_DCHECK(*tag_idx > kTombstone);
        return idx;
      }
    }  // for (idx)
    return kNotFound;
  }

  void EraseInternal(size_t idx) {
    PERFETTO_DCHECK(*get_tag(idx) > kTombstone);
    PERFETTO_DCHECK(size_ > 0 && size_plus_tombstones_ > 0);
    PERFETTO_DCHECK(size_plus_tombstones_ >= size_);
    *get_tag(idx) = kTombstone;
    get_key(idx)->~Key();
    get_value(idx)->~Value();
    size_--;
  }

  PERFETTO_NO_INLINE void GrowAndRehash() {
    const size_t old_capacity = capacity_;
    size_t new_capacity = std::max(old_capacity, size_t(1024));
    size_t old_size_mb = old_capacity * (sizeof(Key) + sizeof(Value));

    // Grow quickly up to 1MB, then chill.
    if (size_ < load_limit_) {
      // If we have a lot of tombstones, don't grow at all, just rehash. The
      // re-hasing loop will remove the tombstones and repack the slots.
    } else if (old_size_mb < 1 * 1024 * 1024) {
      new_capacity *= 8;
    } else {
      new_capacity *= 2;
    }
    std::unique_ptr<uint8_t[]> old_storage(std::move(storage_));
    uint8_t* const old_tags = &old_storage[0];
    Key* const old_keys = reinterpret_cast<Key*>(&old_storage[keys_offset()]);
    Value* const old_values =
        reinterpret_cast<Value*>(&old_storage[values_offset()]);
    size_t old_size = size_;

    Reset(new_capacity);

    size_t new_size = 0;  // Recompute the size.
    for (size_t i = 0; i < old_capacity; ++i) {
      const uint8_t old_tag = old_tags[i];
      if (old_tag != kFreeSlot && old_tag != kTombstone) {
        Insert(std::move(old_keys[i]), std::move(old_values[i]));
        old_keys[i].~Key();  // Destroy the old objects.
        old_values[i].~Value();
        new_size++;
      }
    }
    PERFETTO_DCHECK(new_size == old_size);
    size_ = size_plus_tombstones_ = new_size;
  }

  // Doesn't call destructors. Use Clear() for that.
  PERFETTO_NO_INLINE void Reset(size_t n) {
    PERFETTO_DCHECK((n & (n - 1)) == 0);  // Must be a pow2.

    capacity_ = n;
    max_probe_length_ = 0;
    size_ = 0;
    size_plus_tombstones_ = 0;
    load_limit_ = n * static_cast<size_t>(load_limit_percent_) / 100;
    load_limit_ = std::min(load_limit_, n);

    size_t size_required = values_offset() + values_size();
    storage_.reset(new uint8_t[size_required]);  // Deliberately not 0-filling.
    memset(&storage_[0], 0, tags_size());        // Clear all tags.
    // Deliberately not zero-initializing keys and values.
  }

  inline size_t probe_slot(size_t key_hash, size_t step) {
    return (key_hash + step) & (capacity_ - 1);
  }

  static inline uint8_t hash_to_tag(size_t full_hash) {
    uint8_t tag = full_hash >> (sizeof(full_hash) * 8 - 8);
    // Ensure the hash is always >= 2. We use 0, 1 for kFreeSlot and kTombstone.
    tag += (tag == 0) << 1;
    PERFETTO_DCHECK(tag > 0);
    return tag;
  }

  // The memory layout is: [tags][keys][values].
  size_t tags_size() { return capacity_; }

  size_t keys_offset() { return AlignUp<alignof(Key)>(tags_size()); }
  size_t keys_size() { return capacity_ * AlignUp<alignof(Key)>(sizeof(Key)); }

  size_t values_offset() {
    return AlignUp<alignof(Value)>(keys_offset() + keys_size());
  }
  size_t values_size() {
    return capacity_ * AlignUp<alignof(Value)>(sizeof(Value));
  }

  uint8_t* get_tag(size_t i) { return &storage_[i]; }
  Key* get_key(size_t i) {
    return reinterpret_cast<Key*>(&storage_[keys_offset()]) + i;
  }
  Value* get_value(size_t i) {
    return reinterpret_cast<Value*>(&storage_[values_offset()]) + i;
  }

  size_t capacity_ = 0;
  size_t size_ = 0;
  size_t size_plus_tombstones_ = 0;
  size_t max_probe_length_ = 0;
  size_t load_limit_ = 0;        // Updated every time |capacity_| changes.
  int load_limit_percent_ = 50;  // Load factor limit in % of |capacity_|.

  // These arrays have always the |capacity_| elements.
  std::unique_ptr<uint8_t[]> storage_;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FLAT_HASH_MAP_H_
