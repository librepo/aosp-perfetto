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

#ifndef INCLUDE_PERFETTO_PROTOZERO_PACKED_REPEATED_FIELDS_H_
#define INCLUDE_PERFETTO_PROTOZERO_PACKED_REPEATED_FIELDS_H_

#include <stdint.h>

#include "perfetto/base/logging.h"
#include "perfetto/protozero/proto_utils.h"

namespace protozero {

// This file contains classes used when encoding packed repeated fields.
// To encode such a field, the caller is first expected to accumulate all of the
// values in one of the following types (depending on the wire type of the
// individual elements), defined below:
// * protozero::PackedVarIntBuffer
// * protozero::PackedFixed32Buffer
// * protozero::PackedFixed64Buffer
// Then that buffer is passed to the protozero-generated setters as an argument.
// After calling the setter, the buffer can be destroyed.
//
// The buffer classes by themselves do not own the raw memory used to hold the
// accumulated values, so they need to be instantiated via a subclass that
// implements the storage. This file provides one such type, StackAllocated, for
// buffering the values using the stack.
//
// An example of encoding a packed field:
//   protozero::HeapBuffered<protozero::Message> msg;
//   protozero::StackAllocated<128, protozero::PackedVarIntBuffer> buf;
//   buf.Append(42);
//   buf.Append(-1);
//   msg->set_fieldname(buf);
//   msg.SerializeAsString();
class PackedVarIntBuffer {
 public:
  static constexpr size_t bytes_per_element = 10;

  template <typename T>
  void Append(T value) {
    PERFETTO_CHECK(++appended_elements_ <= element_capacity_);
    ptr_ = proto_utils::WriteVarInt(value, ptr_);
  }

  const uint8_t* data() const { return data_; }
  size_t size() const { return static_cast<size_t>(ptr_ - data_); }

 protected:
  PackedVarIntBuffer(uint8_t* buf, size_t buf_size)
      : data_(buf),
        ptr_(buf),
        element_capacity_(buf_size / bytes_per_element) {}

 private:
  const uint8_t* const data_;
  uint8_t* ptr_;

  size_t appended_elements_ = 0;
  const size_t element_capacity_;
};

template <size_t BytesPerElement>
class PackedFixedSizeBuffer {
 public:
  static constexpr size_t bytes_per_element = BytesPerElement;

  // Note: caller will sometimes have to cast argument to a type with the
  // expected width.
  template <typename T>
  void Append(T value) {
    static_assert(sizeof(T) == BytesPerElement, "invalid arg size");
    PERFETTO_CHECK(ptr_ + BytesPerElement <= data_end_);

    *reinterpret_cast<T*>(ptr_) = value;
    ptr_ += BytesPerElement;
  }

  const uint8_t* data() const { return data_; }
  size_t size() const { return static_cast<size_t>(ptr_ - data_); }

 protected:
  PackedFixedSizeBuffer(uint8_t* buf, size_t buf_size)
      : data_(buf), data_end_(buf + buf_size), ptr_(buf) {}

 private:
  const uint8_t* const data_;
  const uint8_t* const data_end_;
  uint8_t* ptr_;
};

using PackedFixed32Buffer = PackedFixedSizeBuffer<4>;
using PackedFixed64Buffer = PackedFixedSizeBuffer<8>;

template <size_t MaxNumElements, typename PackedBuffer>
class StackAllocated : public PackedBuffer {
 public:
  static constexpr size_t capacity =
      MaxNumElements * PackedBuffer::bytes_per_element;

  StackAllocated() : PackedBuffer(storage_, capacity) {}

 private:
  uint8_t storage_[capacity];
};

}  // namespace protozero

#endif  // INCLUDE_PERFETTO_PROTOZERO_PACKED_REPEATED_FIELDS_H_
