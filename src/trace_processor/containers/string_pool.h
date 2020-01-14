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

#ifndef SRC_TRACE_PROCESSOR_CONTAINERS_STRING_POOL_H_
#define SRC_TRACE_PROCESSOR_CONTAINERS_STRING_POOL_H_

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <unordered_map>
#include <vector>

#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/paged_memory.h"
#include "perfetto/protozero/proto_utils.h"
#include "src/trace_processor/containers/null_term_string_view.h"

namespace perfetto {
namespace trace_processor {

// On 64-bit platforms, the string pool is implemented as a mmaped buffer
// of 4GB with the id being equal ot the offset into this buffer of the string.
// On 32-bit platforms instead, the implementation allocates 32MB blocks of
// mmaped memory with the pointer being directly converted to the id.
constexpr size_t kDefaultBlockSize =
    sizeof(void*) == 8
        ? static_cast<size_t>(4ull * 1024ull * 1024ull * 1024ull) /* 4GB */
        : 32ull * 1024ull * 1024ull /* 32MB */;

// Interns strings in a string pool and hands out compact StringIds which can
// be used to retrieve the string in O(1).
class StringPool {
 public:
  struct Id {
    Id() = default;
    constexpr Id(uint32_t i) : id(i) {}

    bool operator==(const Id& other) const { return other.id == id; }
    bool operator!=(const Id& other) const { return !(other == *this); }
    bool operator<(const Id& other) const { return id < other.id; }

    bool is_null() const { return id == 0u; }

    uint32_t id;
  };

  // Iterator over the strings in the pool.
  class Iterator {
   public:
    Iterator(const StringPool*);

    explicit operator bool() const;
    Iterator& operator++();

    NullTermStringView StringView();
    Id StringId();

   private:
    const StringPool* pool_ = nullptr;
    uint32_t block_id_ = 0;
    uint32_t pool_offset_ = 0;
  };

  StringPool(size_t block_size_bytes = kDefaultBlockSize);
  ~StringPool();

  // Allow std::move().
  StringPool(StringPool&&) noexcept;
  StringPool& operator=(StringPool&&);

  // Disable implicit copy.
  StringPool(const StringPool&) = delete;
  StringPool& operator=(const StringPool&) = delete;

  Id InternString(base::StringView str) {
    if (str.data() == nullptr)
      return Id(0);

    auto hash = str.Hash();
    auto id_it = string_index_.find(hash);
    if (id_it != string_index_.end()) {
      PERFETTO_DCHECK(Get(id_it->second) == str);
      return id_it->second;
    }
    return InsertString(str, hash);
  }

  base::Optional<Id> GetId(base::StringView str) const {
    if (str.data() == nullptr)
      return Id(0u);

    auto hash = str.Hash();
    auto id_it = string_index_.find(hash);
    if (id_it != string_index_.end()) {
      PERFETTO_DCHECK(Get(id_it->second) == str);
      return id_it->second;
    }
    return base::nullopt;
  }

  NullTermStringView Get(Id id) const {
    if (id.id == 0)
      return NullTermStringView();
    return GetFromPtr(IdToPtr(id));
  }

  Iterator CreateIterator() const { return Iterator(this); }

  size_t size() const { return string_index_.size(); }

 private:
  using StringHash = uint64_t;

  struct Block {
    explicit Block(size_t size, uint32_t start_offset)
        : mem_(base::PagedMemory::Allocate(size,
                                           base::PagedMemory::kDontCommit)),
          size_(size),
          start_offset_(start_offset),
          next_offset_(start_offset_) {
      PERFETTO_CHECK(size_ > 0);
    }
    ~Block() = default;

    // Allow std::move().
    Block(Block&&) noexcept = default;
    Block& operator=(Block&&) = default;

    // Disable implicit copy.
    Block(const Block&) = delete;
    Block& operator=(const Block&) = delete;

    uint8_t* Get(uint32_t pool_offset) const {
      return static_cast<uint8_t*>(mem_.Get()) +
             PoolOffsetToBlockOffset(pool_offset);
    }

    Id IdOf(uint32_t pool_offset) const { return PtrToId(Get(pool_offset)); }

    std::pair<bool, Id> TryInsert(base::StringView str);

    uint32_t next_offset() const { return next_offset_; }

    uint32_t start_offset() const { return start_offset_; }

   private:
    // |ptr| should point to the start of the string metadata (i.e. the first
    // byte of the size).
    Id PtrToId(const uint8_t* ptr) const {
      // For a 64 bit architecture, the id is the relative offset of the ptr in
      // the pool's blocks. Usually, there's only a single 4GB block (so
      // start_offset_ will be 0), but if a different block size was configured,
      // there may be more.
      if (sizeof(void*) == 8)
        return Id(PoolOffsetOf(ptr));

      // On 32 bit architectures, the size of the pointer is 32-bit so we simply
      // use the pointer itself as the id.
      // Double cast needed because, on 64 archs, the compiler complains that we
      // are losing information.
      return Id(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(ptr)));
    }

    uint32_t PoolOffsetOf(const uint8_t* ptr) const {
      return BlockOffsetOf(ptr) + start_offset_;
    }

    uint32_t BlockOffsetOf(const uint8_t* ptr) const {
      PERFETTO_DCHECK(Get(start_offset_) <= ptr &&
                      ptr <= Get(start_offset_) + size_);
      return static_cast<uint32_t>(ptr - Get(start_offset_));
    }

    uint32_t PoolOffsetToBlockOffset(uint32_t pool_offset) const {
      PERFETTO_DCHECK(pool_offset >= start_offset_ &&
                      pool_offset - start_offset_ < size_);
      return pool_offset - start_offset_;
    }

    base::PagedMemory mem_;
    size_t size_;

    // The offset of the start of this block relative to the start of the pool.
    // In other words, this is the sum of sizes of all prior blocks in the pool.
    uint32_t start_offset_;  // absolute offset into the pool.

    // The next offset which will be written to in this block relative to the
    // start of the pool. Thus, points to the offset right after the end of the
    // block's filled region.
    uint32_t next_offset_;  // absolute offset into the pool.
  };

  struct BlockComparator {
    bool operator()(const Block& a, const Block& b) const {
      return a.start_offset() < b.start_offset();
    }
    bool operator()(const Block& a, uint32_t b) const {
      return a.start_offset() < b;
    }
    bool operator()(uint32_t a, const Block& b) const {
      return a < b.start_offset();
    }
  };

  friend class Iterator;

  // Number of bytes to reserve for size and null terminator.
  // This is the upper limit on metadata size: 5 bytes for max uint32,
  // plus 1 byte for null terminator. The actual size may be lower.
  static constexpr uint8_t kMaxMetadataSize = 6;

  // Inserts the string with the given hash into the pool
  Id InsertString(base::StringView, uint64_t hash);

  // The returned pointer points to the start of the string metadata (i.e. the
  // first byte of the size).
  const uint8_t* IdToPtr(Id id) const {
    // For a 64 bit architecture, the pointer is an offset into the blocks. If
    // the default block size was configured, there should only be one 4GB
    // block. Otherwise, find the block for the offset.
    if (sizeof(void*) == 8) {
      if (block_size_bytes_ == kDefaultBlockSize) {
        PERFETTO_DCHECK(blocks_.size() == 1);
        return blocks_.back().Get(id.id);
      } else {
        PERFETTO_DCHECK(blocks_.size() >= 1);
        // Find the last block whose start_offset is smaller-or-equal to the
        // offset stored in the id. The std::upper_bound() returns the first
        // block with a strictly larger offset, so subtract one from its result.
        auto it = std::upper_bound(blocks_.begin(), blocks_.end(), id.id,
                                   BlockComparator());
        it--;
        PERFETTO_DCHECK(it >= blocks_.begin() && it < blocks_.end());
        return it->Get(id.id);
      }
    }

    // On a 32 bit architecture, the pointer is the same as the id.
    return reinterpret_cast<uint8_t*>(id.id);
  }

  // |ptr| should point to the start of the string metadata (i.e. the first byte
  // of the size).
  // Returns pointer to the start of the string.
  static const uint8_t* ReadSize(const uint8_t* ptr, uint32_t* size) {
    uint64_t value = 0;
    const uint8_t* str_ptr = protozero::proto_utils::ParseVarInt(
        ptr, ptr + kMaxMetadataSize, &value);
    PERFETTO_DCHECK(str_ptr != ptr);
    PERFETTO_DCHECK(value < std::numeric_limits<uint32_t>::max());
    *size = static_cast<uint32_t>(value);
    return str_ptr;
  }

  // |ptr| should point to the start of the string metadata (i.e. the first byte
  // of the size).
  static NullTermStringView GetFromPtr(const uint8_t* ptr) {
    uint32_t size = 0;
    const uint8_t* str_ptr = ReadSize(ptr, &size);
    return NullTermStringView(reinterpret_cast<const char*>(str_ptr), size);
  }

  void AddBlock(size_t size) {
    blocks_.emplace_back(size, next_block_offset_);
    next_block_offset_ += size;
  }

  // The minimum size of a new block. A larger block may be created if a string
  // is added that is larger than this size.
  size_t block_size_bytes_;

  // The actual memory storing the strings.
  std::vector<Block> blocks_;

  // Starting offset of the next block added to |blocks_|.
  uint32_t next_block_offset_ = 0;

  // Maps hashes of strings to the Id in the string pool.
  // TODO(lalitm): At some point we should benchmark just using a static
  // hashtable of 1M elements, we can afford paying a fixed 8MB here
  std::unordered_map<StringHash, Id> string_index_;
};

}  // namespace trace_processor
}  // namespace perfetto

namespace std {

template <>
struct hash< ::perfetto::trace_processor::StringPool::Id> {
  using argument_type = ::perfetto::trace_processor::StringPool::Id;
  using result_type = size_t;

  result_type operator()(const argument_type& r) const {
    return std::hash<uint32_t>{}(r.id);
  }
};

}  // namespace std

#endif  // SRC_TRACE_PROCESSOR_CONTAINERS_STRING_POOL_H_
