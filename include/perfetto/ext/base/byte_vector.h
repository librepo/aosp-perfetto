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

#ifndef INCLUDE_PERFETTO_EXT_BASE_BYTE_VECTOR_H_
#define INCLUDE_PERFETTO_EXT_BASE_BYTE_VECTOR_H_

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <iterator>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/utils.h"

namespace perfetto {
namespace base {

// An alternative to std::vector<uint8_t>, with the following differences:
// - Resize() doesn't zero-initialize memory.
// - Out-of-bound DCHECKs in debug mode.
// - Emits less code.
// - Overall faster: see byte_vector_benchmark.cc and go/byte-vector-bench.
//
//   Code size differencies vs std::vector<uint8_t>:
//   Resize: https://godbolt.org/z/NQLKmK vs https://godbolt.org/z/DYWZK7
//   push_back: https://godbolt.org/z/MPovCu vs https://godbolt.org/z/WFEJnf
//   std::move: https://godbolt.org/z/Khb3f_ vs https://godbolt.org/z/-bMrBU
class ByteVector {
 public:
  using difference_type = ptrdiff_t;
  using value_type = uint8_t;
  using pointer = uint8_t*;
  using reference = uint8_t&;
  using iterator_category = std::random_access_iterator_tag;

  ByteVector() noexcept = default;

  ~ByteVector() noexcept {
    free(buf_);  // free() can deal with nullptr, no need to re-check.
  }

  // Move operators are used frequently (E.g. when returning) and we want the
  // compiler to see through them.
  ByteVector(ByteVector&& other) noexcept {
    buf_ = other.buf_;
    size_ = other.size_;
    capacity_ = other.capacity_;
    new (&other) ByteVector();  // Reset.
  }

  ByteVector& operator=(ByteVector&& other) {
    // Self-assignment is not valid for move assignment.
    // https://isocpp.org/wiki/faq/assignment-operators#self-assignment-why
    PERFETTO_DCHECK(this != &other);
    this->~ByteVector();
    new (this) ByteVector(std::move(other));
    return *this;
  }

  explicit ByteVector(const ByteVector& other) noexcept {
    buf_ = static_cast<decltype(buf_)>(malloc(other.capacity_));
    memcpy(buf_, other.buf_, other.size_);
    size_ = other.size_;
    capacity_ = other.capacity_;
  }

  ByteVector& operator=(const ByteVector& other) {
    if (PERFETTO_LIKELY(this != &other))
      this->~ByteVector();
    new (this) ByteVector(other);
    return *this;
  }

  void reserve(size_t new_capacity) {
    if (new_capacity > capacity_)
      IncreaseCapacity(new_capacity); }

  void resize(size_t new_size) {
    if (PERFETTO_UNLIKELY(new_size > capacity_))
      IncreaseCapacity(new_size);
    size_ = new_size;
  }

  void push_back(value_type v) {
    const auto old_size = size_;
    resize(size_ + 1);
    buf_[old_size] = v;
  }

  // Expands the vector by adding extra |extra_size| bytes. Returns the pointer
  // to the beginning of the newly appended area. This is to allow:
  // uint8_t* wptr = buffer.GrowBy(src.size() + 1);
  // *(wptr++) = preamble;
  // memcpy(wptr, src.data(), src.size());
  uint8_t* GrowBy(size_t extra_size) {
    const auto old_size = size_;
    resize(old_size + extra_size);
    return begin() + old_size;
  }

  void ShrinkToPtr(uint8_t* wptr) {
    PERFETTO_DCHECK(wptr >= begin() && wptr <= end());
    const size_t new_size = static_cast<size_t>(wptr - begin());
    resize(new_size);
    // No re-allocation can happen when shrinking.
    PERFETTO_DCHECK(wptr == begin() + new_size);
  }

  void Append(const void* data, size_t size) {
    uint8_t* wptr = GrowBy(size);
    memcpy(wptr, data, size);
  }

  void clear() { size_ = 0; }

  value_type* begin() { return buf_; }
  value_type* end() { return buf_ + size_; }

  const value_type* begin() const { return buf_; }
  const value_type* end() const { return buf_ + size_; }

  size_t size() const { return size_; }

  value_type* data() { return buf_; }
  const value_type* data() const { return buf_; }

  value_type& operator[](size_t i) {
    PERFETTO_DCHECK(i < static_cast<size_t>(size_));
    return *(buf_ + i);
  }

  const value_type& operator[](size_t i) const {
    return const_cast<ByteVector&>(*this)[i];
  }

 private:
  void IncreaseCapacity(size_t new_cap) {
    static constexpr size_t kGrowth = 16384;
    static_assert((kGrowth & (kGrowth - 1)) == 0, "must be a power of 2");
    size_t new_capacity = std::max(new_cap, capacity_ * 2);
    new_capacity = (new_capacity + kGrowth) & ~(kGrowth - 1);

    buf_ = static_cast<decltype(buf_)>(realloc(buf_, new_capacity));
    capacity_ = new_capacity;
  }

  uint8_t* buf_ = nullptr;
  size_t size_ = 0;
  size_t capacity_ = 0;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_BYTE_VECTOR_H_
