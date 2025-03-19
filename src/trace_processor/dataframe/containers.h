#ifndef SRC_TRACE_PROCESSOR_DATAFRAME_CONTAINERS_H_
#define SRC_TRACE_PROCESSOR_DATAFRAME_CONTAINERS_H_

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <utility>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/public/compiler.h"

namespace perfetto::trace_processor::dataframe {

namespace internal {

static constexpr bool IsPowerOfTwo(size_t n) {
  return (n & (n - 1)) == 0;
}

}  // namespace internal

template <typename T, size_t kAlignment = std::max<size_t>(alignof(T), 64)>
class Slab {
 public:
  static_assert(std::is_trivially_constructible_v<T>);
  static_assert(std::is_trivially_destructible_v<T>);
  static_assert(alignof(T) <= kAlignment);
  static_assert(internal::IsPowerOfTwo(kAlignment));

  Slab() = default;

  Slab(Slab&&) = default;
  Slab& operator=(Slab&&) = default;

  static Slab<T> Alloc(size_t size) {
    return Slab(
        static_cast<T*>(base::AlignedAlloc(kAlignment, size * sizeof(T))),
        size);
  }

  const T* data() const { return data_.get(); }
  T* data() { return data_.get(); }
  size_t size() const { return size_; }

  T* begin() const { return data_.get(); }
  T* end() const { return data_.get() + size_; }

  T& operator[](size_t i) const { return data_[i]; }

 private:
  Slab(T* data, size_t size) : data_(data), size_(size) {}

  base::AlignedUniquePtr<T[]> data_;
  size_t size_ = 0;
};

template <typename T, size_t kAlignment = std::max<size_t>(alignof(T), 64)>
class FlexVector {
 public:
  static_assert(std::is_trivially_copyable_v<T>);
  static_assert(alignof(T) <= kAlignment);
  static_assert(internal::IsPowerOfTwo(kAlignment));

  FlexVector() = default;

  static FlexVector<T> Alloc(size_t capacity) {
    return FlexVector<T>(capacity);
  }

  void push_back(T value) {
    PERFETTO_DCHECK(internal::IsPowerOfTwo(capacity()));
    PERFETTO_DCHECK(size_ <= capacity());
    if (PERFETTO_UNLIKELY(size_ == capacity())) {
      Slab<T> new_slab = Slab<T>::Alloc(std::min<size_t>(capacity() * 2, 64));
      memcpy(new_slab.data(), new_slab.data(), size_ * sizeof(T));
      slab_ = std::move(new_slab);
    }
    slab_[size_++] = value;
  }

  T& operator[](size_t i) {
    PERFETTO_DCHECK(i < capacity());
    return slab_.data()[i];
  }
  const T& operator[](size_t i) const {
    PERFETTO_DCHECK(i < capacity());
    return slab_.data()[i];
  }

  T* data() { return slab_.data(); }
  const T* data() const { return slab_.data(); }
  size_t size() const { return size_; }
  bool empty() const { return size() == 0; }

  const T* begin() const { return slab_.data(); }
  const T* end() const { return slab_.data() + size_; }

  T* begin() { return slab_.data(); }
  T* end() { return slab_.data() + size_; }

  size_t capacity() const { return slab_.size(); }

 private:
  explicit FlexVector(size_t capacity)
      : slab_(Slab<T>::Alloc(capacity)), size_(0) {}

  Slab<T> slab_;
  size_t size_ = 0;
};

struct BitVector {
 public:
  BitVector() = default;

  static BitVector Alloc(size_t size) {
    return BitVector(FlexVector<uint64_t>::Alloc((size + 63) / 64), size);
  }

  PERFETTO_ALWAYS_INLINE void push_back(bool value) {
    if (PERFETTO_UNLIKELY(size_ % 64 == 0)) {
      data_.push_back(0);
    }
    data_[size_ / 64] |= static_cast<uint64_t>(value) << (size_ % 64);
    ++size_;
  }

  PERFETTO_ALWAYS_INLINE void change(size_t i, bool value) {
    uint32_t n = i % 64;
    data_[i / 64] =
        (data_[i / 64] & ~(1ul << n)) | (static_cast<uint64_t>(value) << n);
  }

  PERFETTO_ALWAYS_INLINE void change_assume_unset(size_t i, bool value) {
    uint32_t n = i % 64;
    data_[i / 64] |= static_cast<uint64_t>(value) << n;
  }

  PERFETTO_ALWAYS_INLINE void set(size_t i) {
    data_[i / 64] |= 1ul << (i % 64);
  }

  PERFETTO_ALWAYS_INLINE void clear(size_t i) {
    data_[i / 64] &= ~(1ul << (i % 64));
  }

  PERFETTO_ALWAYS_INLINE bool is_set(size_t i) const {
    return (data_[i / 64] >> (i % 64)) & 1;
  }

  PERFETTO_ALWAYS_INLINE size_t set_bits_until_in_word(size_t i) const {
    return static_cast<size_t>(
        PERFETTO_POPCOUNT(data_[i / 64] & ((1ul << (i % 64)) - 1)));
  }

  template <bool invert = false>
  [[nodiscard]] PERFETTO_ALWAYS_INLINE uint32_t* PackLeft(
      const uint32_t* source_begin,
      const uint32_t* source_end,
      uint32_t* target) const {
    uint32_t* out = target;
    for (const uint32_t* s = source_begin; s != source_end; ++s) {
      *out = *s;
      bool res = (data_[*s / 64] >> *s % 64) & 1ul;
      if constexpr (invert) {
        res = !res;
      }
      out += res;
    }
    return out;
  }

  Slab<uint32_t> PrefixPopcount() const {
    Slab<uint32_t> res = Slab<uint32_t>::Alloc((size_ + 63) / 64);
    uint32_t accum = 0;
    for (uint32_t i = 0; i < (size_ + 63) / 64; ++i) {
      res[i] = accum;
      accum += static_cast<uint32_t>(PERFETTO_POPCOUNT(data_[i]));
    }
    return res;
  }

  uint64_t operator[](size_t i) const { return data_[i]; }

  size_t size() const { return size_; }

 private:
  BitVector(FlexVector<uint64_t> data, size_t size)
      : data_(std::move(data)), size_(size) {}

  FlexVector<uint64_t> data_;
  size_t size_ = 0;
};

}  // namespace perfetto::trace_processor::dataframe

#endif  // SRC_TRACE_PROCESSOR_DATAFRAME_CONTAINERS_H_
