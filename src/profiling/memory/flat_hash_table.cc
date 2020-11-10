/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "src/profiling/memory/flat_hash_table.h"

#include <atomic>
#include <functional>
#include <tuple>

#include <inttypes.h>

#include "perfetto/base/logging.h"

namespace perfetto {
namespace profiling {
namespace {
uint64_t SecondaryHash(uint64_t x) {
  // This needs to be relatively prime with respect to the hash table size.
  // We let the hash table size be a power of two (all divisors are 2), and
  // force this value to be odd (2 is not a divider).
  return 1 | (std::hash<uint64_t>{}(~x) << 1);
}

}  // namespace

FlatHashTable::FlatHashTable(uint64_t empty_value,
                             uint64_t deleted_value,
                             std::atomic<uint64_t>* mem,
                             size_t size)
    : empty_value_(empty_value),
      deleted_value_(deleted_value),
      mem_(mem),
      load_(0),
      size_(size),
      max_load_(size_ / 2 + size_ / 4) {
  is_degenerated_.store(false, std::memory_order_release);
}

std::pair<std::atomic<uint64_t>*, uint64_t> FlatHashTable::FindBucket(
    uint64_t key) {
  uint64_t hash = std::hash<uint64_t>{}(key);

  size_t bucket = hash % size_;
  uint64_t bucket_value = mem_[bucket].load(std::memory_order_relaxed);

  uint64_t secondary_hash = SecondaryHash(key);

  uint64_t some_deleted = size_;
  for (size_t i = 0; i < 1 + (size_ / 2); ++i) {
    if (bucket_value == empty_value_) {
      if (some_deleted != size_) {
        return {&mem_[some_deleted], deleted_value_};
      }
      return {&mem_[bucket], bucket_value};
    }
    if (bucket_value == key) {
      return {&mem_[bucket], bucket_value};
    }
    bucket = (hash + i * secondary_hash) % size_;
    bucket_value = mem_[bucket].load(std::memory_order_relaxed);
    if (bucket_value == deleted_value_) {
      some_deleted = bucket;
    }
  }
  return {nullptr, 0};
}

void FlatHashTable::Reset() {
  if (!mem_)
    return;

  for (size_t i = 0; i < size_; ++i) {
    mem_[i].store(empty_value_, std::memory_order_relaxed);
  }
  load_.store(0, std::memory_order_relaxed);
  is_degenerated_.store(false, std::memory_order_release);
}
void FlatHashTable::Poison() {
  mem_ = nullptr;
  size_ = 0;
  Degenerate();
}

}  // namespace profiling
}  // namespace perfetto
