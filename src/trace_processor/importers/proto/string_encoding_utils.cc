
/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include "src/trace_processor/importers/proto/string_encoding_utils.h"

#include <cstdint>
#include <iostream>
#include <string>
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/public/compiler.h"

namespace perfetto {
namespace trace_processor {
namespace {

inline uint16_t ByteSwap16(uint16_t x) {
#if PERFETTO_BUILDFLAG(PERFETTO_COMPILER_MSVC)
  return _byteswap_ushort(x);
#else
  return __builtin_bswap16(x);
#endif
}
using CodePoint = uint32_t;

struct Utf8 {
  static constexpr uint8_t kContinuationHeader = 0x80;
  static constexpr uint8_t kContinuationValueMask = 0x3F;
  static constexpr uint8_t kContinuationBits = 6;

  static constexpr uint8_t k2ByteHeader = 0xC0;
  static constexpr uint8_t k2ByteValueMask = 0x1F;

  static constexpr uint8_t k3ByteHeader = 0xE0;
  static constexpr uint8_t k3ByteValueMask = 0x0F;

  static constexpr uint8_t k4ByteHeader = 0xF0;
  static constexpr uint8_t k4ByteValueMask = 0x07;

  static constexpr CodePoint k1ByteMaxCodepoint = 0x7F;
  static constexpr CodePoint k2ByteMaxCodepoint = 0x7FF;
  static constexpr CodePoint k3ByteMaxCodepoint = 0xFFFF;
  static constexpr CodePoint k4ByteMaxCodepoint = 0x10FFFF;

  static void Append(CodePoint code_point, std::string& out) {
    if (code_point <= k1ByteMaxCodepoint) {
      out.push_back(static_cast<char>(code_point));
      return;
    }

    if (code_point <= k2ByteMaxCodepoint) {
      uint8_t byte_2 =
          kContinuationHeader + (code_point & kContinuationValueMask);
      code_point >>= kContinuationBits;
      uint8_t byte_1 = k2ByteHeader + (code_point & k2ByteValueMask);
      out.push_back(static_cast<char>(byte_1));
      out.push_back(static_cast<char>(byte_2));
      return;
    }

    if (code_point <= k3ByteMaxCodepoint) {
      uint8_t byte_3 =
          kContinuationHeader + (code_point & kContinuationValueMask);
      code_point >>= kContinuationBits;
      uint8_t byte_2 =
          kContinuationHeader + (code_point & kContinuationValueMask);
      code_point >>= kContinuationBits;
      uint8_t byte_1 = k3ByteHeader + (code_point & k3ByteValueMask);
      out.push_back(static_cast<char>(byte_1));
      out.push_back(static_cast<char>(byte_2));
      out.push_back(static_cast<char>(byte_3));
      return;
    }

    if (code_point <= k4ByteMaxCodepoint) {
      uint8_t byte_4 =
          kContinuationHeader + (code_point & kContinuationValueMask);
      code_point >>= kContinuationBits;
      uint8_t byte_3 =
          kContinuationHeader + (code_point & kContinuationValueMask);
      code_point >>= kContinuationBits;
      uint8_t byte_2 =
          kContinuationHeader + (code_point & kContinuationValueMask);
      code_point >>= kContinuationBits;
      uint8_t byte_1 = k4ByteHeader + (code_point & k4ByteValueMask);
      out.push_back(static_cast<char>(byte_1));
      out.push_back(static_cast<char>(byte_2));
      out.push_back(static_cast<char>(byte_3));
      out.push_back(static_cast<char>(byte_4));
      return;
    }

    std::cout << code_point << std::endl;
    PERFETTO_CHECK(false);
  }
};

enum class Endianess {
  kBigEndian,
  kLittleEndian,
};

using Utf16CodeUnit = uint16_t;

template <Endianess endianess>
class Utf16CodeUnitIterator {
 public:
  explicit Utf16CodeUnitIterator(const void* data) {
    PERFETTO_CHECK(reinterpret_cast<uintptr_t>(data) % alignof(Utf16CodeUnit) ==
                   0);
    ptr_ = reinterpret_cast<const Utf16CodeUnit*>(data);
  }

  bool operator==(const Utf16CodeUnitIterator& other) const {
    return ptr_ == other.ptr_;
  }

  bool operator!=(const Utf16CodeUnitIterator& other) const {
    return ptr_ != other.ptr_;
  }

  Utf16CodeUnit operator*() const {
    return endianess == MachineEndianess() ? *ptr_ : ByteSwap16(*ptr_);
  }

  Utf16CodeUnitIterator& operator++() {
    ++ptr_;
    return *this;
  }

  Utf16CodeUnitIterator operator++(int) {
    Utf16CodeUnitIterator old = *this;
    ++ptr_;
    return old;
  }

 private:
  static constexpr Endianess MachineEndianess() {
#if defined(PERFETTO_IS_LITTLE_ENDIAN)
    return Endianess::kLittleEndian;
#else
    retrun Endianess::kBigEndian;
#endif
  }
  const Utf16CodeUnit* ptr_;
};

template <Endianess endianess>
class Utf16Iterator {
 public:
  static constexpr uint16_t kSurrogateMask = 0xFC00;
  static constexpr uint16_t kHighSurrogate = 0xD800;
  static constexpr uint16_t kLowSurrogate = 0xDC00;

  static constexpr CodePoint kSurrogateCodepointOffset = 0x10000;
  static constexpr CodePoint kSurrogateCodepointBits = 10;
  static constexpr CodePoint kSurrogateCodepointMask =
      (1u << kSurrogateCodepointBits) - 1;

  CodePoint kInvalidCodePoint = 0xFFFD;

  explicit Utf16Iterator(base::StringView utf16)
      : current_(utf16.data()), end_(utf16.end()) {}

  bool HasMore() const { return current_ != end_; }

  CodePoint NextCodePoint() {
    Utf16CodeUnit maybe_surrogate = *current_ & kSurrogateMask;
    if (PERFETTO_UNLIKELY(maybe_surrogate == kLowSurrogate)) {
      ++current_;
      return kInvalidCodePoint;
    }

    if (PERFETTO_LIKELY(maybe_surrogate != kHighSurrogate)) {
      return *(current_++);
    }

    Utf16CodeUnit high = *current_;
    ++current_;

    if (PERFETTO_UNLIKELY(!HasMore())) {
      return kInvalidCodePoint;
    }

    if (PERFETTO_UNLIKELY((*current_ & kSurrogateMask) != kLowSurrogate)) {
      ++current_;
      return kInvalidCodePoint;
    }

    Utf16CodeUnit low = *current_;
    ++current_;

    CodePoint code_point = (high & kSurrogateCodepointMask);
    code_point <<= kSurrogateCodepointBits;
    code_point += (low & kSurrogateCodepointMask);
    code_point += kSurrogateCodepointOffset;

    return code_point;
  }

 private:
  Utf16CodeUnitIterator<endianess> current_;
  const Utf16CodeUnitIterator<endianess> end_;
};

using Utf16LeIterator = Utf16Iterator<Endianess::kLittleEndian>;
using Utf16BeIterator = Utf16Iterator<Endianess::kBigEndian>;

}  // namespace

std::string ConvertLatin1ToUtf8(base::StringView latin1) {
  size_t res_size = latin1.size();
  for (const char* c = latin1.begin(); c != latin1.end(); ++c) {
    CodePoint code_point = static_cast<unsigned char>(*c);
    if (code_point > Utf8::k1ByteMaxCodepoint) {
      ++res_size;
    }
  }

  std::string res;
  res.reserve(res_size);
  for (const char* c = latin1.begin(); c != latin1.end(); ++c) {
    CodePoint code_point = static_cast<unsigned char>(*c);
    Utf8::Append(code_point, res);
  }
  return res;
}

std::string ConvertUtf16LeToUtf8(base::StringView utf16_le) {
  std::string res;
  for (Utf16LeIterator iter(utf16_le); iter.HasMore();) {
    Utf8::Append(iter.NextCodePoint(), res);
  }
  return res;
}

std::string ConvertUtf16BeToUtf8(base::StringView utf16_le) {
  std::string res;
  for (Utf16BeIterator iter(utf16_le); iter.HasMore();) {
    Utf8::Append(iter.NextCodePoint(), res);
  }
  return res;
}

}  // namespace trace_processor
}  // namespace perfetto
