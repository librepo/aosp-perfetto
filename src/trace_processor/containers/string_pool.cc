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

#include "src/trace_processor/containers/string_pool.h"

#include <limits>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/utils.h"

namespace perfetto {
namespace trace_processor {

StringPool::StringPool(size_t block_size_bytes)
    : block_size_bytes_(block_size_bytes > 0 ? block_size_bytes
                                             : kDefaultBlockSize) {
  AddBlock(block_size_bytes_);

  // Reserve a slot for the null string.
  PERFETTO_CHECK(blocks_.back().TryInsert(NullTermStringView()).first);
}

StringPool::~StringPool() = default;

StringPool::StringPool(StringPool&&) noexcept = default;
StringPool& StringPool::operator=(StringPool&&) = default;

StringPool::Id StringPool::InsertString(base::StringView str, uint64_t hash) {
  // Try and find enough space in the current block for the string and the
  // metadata (varint-encoded size + the string data + the null terminator).
  bool success;
  Id string_id;
  std::tie(success, string_id) = blocks_.back().TryInsert(str);
  if (PERFETTO_UNLIKELY(!success)) {
    // This means the block did not have enough space. This should only happen
    // if the block size is small.
    PERFETTO_CHECK(block_size_bytes_ <= std::numeric_limits<uint32_t>::max());

    // Add a new block to store the data. If the string is larger that the
    // default block size, add a bigger block exlusively for this string.
    if (str.size() + kMaxMetadataSize > block_size_bytes_) {
      AddBlock(str.size() + base::AlignUp<base::kPageSize>(kMaxMetadataSize));
    } else {
      AddBlock(block_size_bytes_);
    }

    // Try and reserve space again - this time we should definitely succeed.
    std::tie(success, string_id) = blocks_.back().TryInsert(str);
    PERFETTO_CHECK(success);
  }

  // Add a mapping from the hash to the string_id.
  string_index_.emplace(hash, string_id);
  return string_id;
}

std::pair<bool, StringPool::Id> StringPool::Block::TryInsert(
    base::StringView str) {
  auto str_size = str.size();
  size_t max_offset =
      static_cast<size_t>(next_offset_) + str_size + kMaxMetadataSize;
  if (max_offset > start_offset_ + size_)
    return std::make_pair(false, Id(0));

  // Ensure that we commit up until the end of the string to memory.
  mem_.EnsureCommitted(max_offset - start_offset_);

  // Get where we should start writing this string.
  uint8_t* begin = Get(next_offset_);

  // First write the size of the string using varint encoding.
  uint8_t* end = protozero::proto_utils::WriteVarInt(str_size, begin);

  // Next the string itself.
  if (PERFETTO_LIKELY(str_size > 0)) {
    memcpy(end, str.data(), str_size);
    end += str_size;
  }

  // Finally add a null terminator.
  *(end++) = '\0';

  // Update the offset for the next string (end offset of the block).
  next_offset_ = PoolOffsetOf(end);

  // Return the id.
  return std::make_pair(true, PtrToId(begin));
}

StringPool::Iterator::Iterator(const StringPool* pool) : pool_(pool) {}

StringPool::Iterator& StringPool::Iterator::operator++() {
  PERFETTO_DCHECK(block_id_ < pool_->blocks_.size());

  // Try and go to the next string in the current block.
  const auto& block = pool_->blocks_[block_id_];

  // Find the size of the string at the current offset in the block
  // and increment the offset by that size.
  uint32_t str_size = 0;
  const uint8_t* ptr = block.Get(pool_offset_);
  const uint8_t* end_ptr = ReadSize(ptr, &str_size);
  end_ptr += str_size + 1;
  pool_offset_ += static_cast<uint32_t>(end_ptr - ptr);

  // If we're out of bounds for this block, go to the next block.
  if (block.next_offset() <= pool_offset_) {
    block_id_++;
    if (*this)
      pool_offset_ = pool_->blocks_[block_id_].start_offset();
  }
  return *this;
}

StringPool::Iterator::operator bool() const {
  return block_id_ < pool_->blocks_.size();
}

NullTermStringView StringPool::Iterator::StringView() {
  PERFETTO_DCHECK(block_id_ < pool_->blocks_.size());
  PERFETTO_DCHECK(pool_offset_ < pool_->blocks_[block_id_].next_offset());

  // If we're at offset 0, we have the null string.
  if (pool_offset_ == 0)
    return NullTermStringView();
  return GetFromPtr(pool_->blocks_[block_id_].Get(pool_offset_));
}

StringPool::Id StringPool::Iterator::StringId() {
  PERFETTO_DCHECK(block_id_ < pool_->blocks_.size());
  PERFETTO_DCHECK(pool_offset_ < pool_->blocks_[block_id_].next_offset());

  // If we're at offset 0, we have the null string which has id 0.
  if (pool_offset_ == 0)
    return 0;
  return pool_->blocks_[block_id_].IdOf(pool_offset_);
}

}  // namespace trace_processor
}  // namespace perfetto
