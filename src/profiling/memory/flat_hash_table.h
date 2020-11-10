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

#ifndef SRC_PROFILING_MEMORY_FLAT_HASH_TABLE_H_
#define SRC_PROFILING_MEMORY_FLAT_HASH_TABLE_H_

#include <atomic>
#include <tuple>

#include <inttypes.h>

#include "perfetto/base/logging.h"

namespace perfetto {
namespace profiling {

class FlatHashTable {
 public:
  FlatHashTable() = default;

  FlatHashTable(uint64_t empty_value,
                uint64_t deleted_value,
                std::atomic<uint64_t>* mem,
                size_t size);

  void Init(uint64_t empty_value,
            uint64_t deleted_value,
            std::atomic<uint64_t>* mem,
            size_t size) {
    empty_value_ = empty_value;
    deleted_value_ = deleted_value;
    mem_ = mem;
    size_ = size;
    // 75 %.
    max_load_ = size_ / 2 + size_ / 4;
    load_.store(0, std::memory_order_relaxed);
    is_degenerated_.store(false, std::memory_order_release);
  }

  void Add(uint64_t key) {
    if (is_degenerated_.load(std::memory_order_acquire)) {
      return;
    }
    std::atomic<uint64_t>* bucket;
    uint64_t prev_value;
    do {
      std::tie(bucket, prev_value) = FindBucket(key);
      if (!bucket) {
        Degenerate();
        return;
      }

      if (prev_value == key) {
        return;
      }
    } while (!bucket->compare_exchange_weak(prev_value, key));
    size_t prev_load = load_.fetch_add(1, std::memory_order_relaxed);
    if (prev_load >= max_load_) {
      Degenerate();
    }
  }
  bool Delete(uint64_t key) {
    if (is_degenerated_.load(std::memory_order_acquire)) {
      return true;
    }
    std::atomic<uint64_t>* bucket;
    uint64_t prev_value;
    std::tie(bucket, prev_value) = FindBucket(key);
    if (!bucket) {
      Degenerate();
      return true;
    }
    if (prev_value != key) {
      return false;
    }
    load_.fetch_sub(1, std::memory_order_relaxed);
    bucket->store(deleted_value_, std::memory_order_relaxed);
    return true;
  }
  bool ContainsForTesting(uint64_t key) {
    if (is_degenerated_.load(std::memory_order_acquire)) {
      return true;
    }
    std::atomic<uint64_t>* bucket;
    uint64_t prev_value;
    std::tie(bucket, prev_value) = FindBucket(key);
    if (!bucket) {
      Degenerate();
      return true;
    }
    return prev_value == key;
  }

  void Reset();
  void Poison();

 private:
  std::pair<std::atomic<uint64_t>*, uint64_t> FindBucket(uint64_t key);
  void Degenerate() {
    bool was = is_degenerated_.exchange(true, std::memory_order_release);
    if (!was) {
      PERFETTO_LOG("Address table degenerated.");
    }
  }

  uint64_t empty_value_;
  uint64_t deleted_value_;
  std::atomic<uint64_t>* mem_;
  std::atomic<size_t> load_;
  size_t size_;
  size_t max_load_;

  // Empty tables are degenerated;
  std::atomic<bool> is_degenerated_;
};

}  // namespace profiling
}  // namespace perfetto

#endif  // SRC_PROFILING_MEMORY_FLAT_HASH_TABLE_H_
