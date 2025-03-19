/*
 * Copyright (C) 2025 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_DATAFRAME_DATAFRAME_H_
#define SRC_TRACE_PROCESSOR_DATAFRAME_DATAFRAME_H_

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/base64.h"
#include "perfetto/ext/base/small_vector.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/public/compiler.h"
#include "src/trace_processor/containers/null_term_string_view.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/dataframe/containers.h"
#include "src/trace_processor/util/glob.h"
#include "src/trace_processor/util/regex.h"

namespace perfetto::trace_processor::dataframe {

struct Constraint {
  enum class Op : uint8_t {
    kEq,
    kNe,
    kLt,
    kLe,
    kGt,
    kGe,
    kIsNotNull,
    kIsNull,
    kGlob,
    kRegex,
  };

  // Input parameters.
  uint32_t column_index;
  uint32_t original_index;
  Op op;

  // Output parameters.
  std::optional<uint32_t> value_index;
};

struct ColumnSchema {
  std::string name;
  enum : uint8_t {
    kId,
    kUint32,
    kInt32,
    kInt64,
    kDouble,
    kString,
  } type = kId;
  enum { kSparseNull, kDenseNull, kNonNull } nullability = kNonNull;
  enum {
    kUnsorted,
    kSorted,
    kSetId,
  } sort_state = type == kId ? kSorted : kUnsorted;
};

struct InsertId {};

using InsertValue = std::variant<InsertId,
                                 uint32_t,
                                 int32_t,
                                 int64_t,
                                 double,
                                 nullptr_t,
                                 StringPool::Id>;

using ConstraintValue = std::variant<nullptr_t, int64_t, double, const char*>;

struct Visitor {
  void Column(int64_t);
  void Column(double);
  void Column(NullTermStringView);
  void Column(nullptr_t);
  void Column(uint32_t value);
  void Column(int32_t value);
};

namespace impl {

class Storage {
 public:
  struct Id {
    uint32_t size;
  };
  template <typename T>
  using Numeric = FlexVector<T>;
  using String = FlexVector<StringPool::Id>;

  Storage(Storage::Id data) : data_(std::move(data)) {}
  Storage(Numeric<uint32_t> data) : data_(std::move(data)) {}
  Storage(Numeric<int32_t> data) : data_(std::move(data)) {}
  Storage(Numeric<int64_t> data) : data_(std::move(data)) {}
  Storage(Numeric<double> data) : data_(std::move(data)) {}
  Storage(String data) : data_(std::move(data)) {}

  template <typename T>
  T& uget() {
    return base::unchecked_get<T>(data_);
  }
  template <typename T>
  const T& uget() const {
    return base::unchecked_get<T>(data_);
  }
  template <typename T>
  auto* udata() {
    return uget<T>().data();
  }
  template <typename T>
  const auto* udata() const {
    return uget<T>().data();
  }

 private:
  using Variant = std::variant<Id,
                               Numeric<uint32_t>,
                               Numeric<int32_t>,
                               Numeric<int64_t>,
                               Numeric<double>,
                               String>;
  Variant data_;
};

class Overlay {
 private:
  template <typename T>
  static constexpr uint32_t TypeIndex() {
    return base::variant_index<Variant, T>();
  }

 public:
  struct None {};
  struct SparseNull {
    BitVector& operator*() { return bit_vector; }
    const BitVector& operator*() const { return bit_vector; }
    BitVector bit_vector;
  };
  struct DenseNull {
    BitVector& operator*() { return bit_vector; }
    const BitVector& operator*() const { return bit_vector; }
    BitVector bit_vector;
  };

  Overlay(None n) : data_(std::move(n)) {}
  Overlay(SparseNull data) : data_(std::move(data)) {}
  Overlay(DenseNull data) : data_(std::move(data)) {}

  template <typename T>
  T& uget() {
    return base::unchecked_get<T>(data_);
  }
  template <typename T>
  const T& uget() const {
    return base::unchecked_get<T>(data_);
  }

  BitVector* GetNullBitVector() {
    switch (data_.index()) {
      case TypeIndex<Overlay::SparseNull>():
        return &*uget<Overlay::SparseNull>();
      case TypeIndex<Overlay::DenseNull>():
        return &*uget<Overlay::DenseNull>();
      default:
        return nullptr;
    }
  }
  const BitVector* GetNullBitVector() const {
    switch (data_.index()) {
      case TypeIndex<Overlay::SparseNull>():
        return &*uget<Overlay::SparseNull>();
      case TypeIndex<Overlay::DenseNull>():
        return &*uget<Overlay::DenseNull>();
      default:
        return nullptr;
    }
  }

 private:
  using Variant = std::variant<None, SparseNull, DenseNull>;

  Variant data_;
};

namespace constraint {

struct ValueRef {
  uint32_t index;
};

}  // namespace constraint

namespace reg {

struct RefBase {
  uint32_t index;
};

template <typename T>
struct Ref {
  uint32_t index;
  static constexpr bool VerifyPreconditions() {
    static_assert(std::is_trivial_v<Ref<T>>);
    static_assert(sizeof(Ref<T>) == sizeof(uint32_t));
    return true;
  }
  static constexpr bool kPreconditions = VerifyPreconditions();
};

template <typename T>
struct InputRef : Ref<T> {
  static constexpr bool VerifyPreconditions() {
    static_assert(std::is_trivial_v<InputRef<T>>);
    static_assert(sizeof(InputRef<T>) == sizeof(uint32_t));
    return true;
  }
  static constexpr bool kPreconditions = VerifyPreconditions();
};

template <typename T>
struct OutputRef : Ref<T> {
  static constexpr bool VerifyPreconditions() {
    static_assert(std::is_trivial_v<OutputRef<T>>);
    static_assert(sizeof(OutputRef<T>) == sizeof(uint32_t));
    return true;
  }
  static constexpr bool kPreconditions = VerifyPreconditions();
};

template <typename T>
struct UpdateRef : Ref<T> {};

struct Empty {};
struct PrefixPopcount {
  uint32_t* operator*() { return value.data(); }
  const uint32_t* operator*() const { return value.data(); }
  uint32_t col;
  // TODO(lalitm): push this into the main index memory.
  Slab<uint32_t> value;
};
struct Indices {
  uint32_t* b;
  uint32_t* e;

  size_t size() const { return static_cast<size_t>(e - b); }
};
struct Range {
  uint32_t b;
  uint32_t e;

  size_t size() const { return e - b; }
};

using Register = std::variant<Empty, PrefixPopcount, Range, Indices>;

}  // namespace reg

enum class NumericFilterOp : uint32_t {
  kEq = static_cast<uint8_t>(Constraint::Op::kEq),
  kNe = static_cast<uint8_t>(Constraint::Op::kNe),
  kLt = static_cast<uint8_t>(Constraint::Op::kLt),
  kLe = static_cast<uint8_t>(Constraint::Op::kLe),
  kGt = static_cast<uint8_t>(Constraint::Op::kGt),
  kGe = static_cast<uint8_t>(Constraint::Op::kGe),
};

enum class StringFilterOp : uint32_t {
  kEq = static_cast<uint8_t>(Constraint::Op::kEq),
  kNe = static_cast<uint8_t>(Constraint::Op::kNe),
  kLt = static_cast<uint8_t>(Constraint::Op::kLt),
  kLe = static_cast<uint8_t>(Constraint::Op::kLe),
  kGt = static_cast<uint8_t>(Constraint::Op::kGt),
  kGe = static_cast<uint8_t>(Constraint::Op::kGe),
  kGlob = static_cast<uint8_t>(Constraint::Op::kGlob),
  kRegex = static_cast<uint8_t>(Constraint::Op::kRegex),
};

enum class NullFilterOp : uint32_t {
  kIsNotNull = static_cast<uint8_t>(Constraint::Op::kIsNotNull),
  kIsNull = static_cast<uint8_t>(Constraint::Op::kIsNull),
};

enum class RangeFilterOp : uint32_t {
  kEqual,
  kLowerBound,
  kUpperBound,
};

namespace bytecode {

struct Bytecode {
  uint32_t option;
  uint8_t args_buffer[20];

 protected:
  template <typename T>
  static constexpr auto MakeOffsetsArray() {
    constexpr auto kOffsets = MakeOffsetsArrayImpl<T>(
        std::make_index_sequence<std::tuple_size_v<T>>());
    static_assert(kOffsets[std::tuple_size_v<T>] == sizeof(args_buffer));
    return kOffsets;
  }
  template <typename T, size_t... I>
  static constexpr auto MakeOffsetsArrayImpl(std::index_sequence<I...>) {
    std::array<uint32_t, std::tuple_size_v<T> + 1> offsets{};
    ((offsets[I + 1] = offsets[I] + sizeof(std::tuple_element_t<I, T>)), ...);
    // Ensure that all the types have aligned offsets. If you start getting
    // complaints about "kOffsets not being initialized by a constant
    // expression", this check is likely to blame.
    ((offsets[I + 1] % alignof(std::tuple_element_t<I, T>) == 0
          ? void()
          : PERFETTO_ELOG("Type index %zu is not aligned to %zu", I,
                          alignof(std::tuple_element_t<I, T>))),
     ...);
    return offsets;
  }
};
static_assert(std::is_trivially_copyable_v<Bytecode>);
static_assert(sizeof(Bytecode) == 24);

#define PERFETTO_DATAFRAME_BYTECODE_IMPL(t1, n1, t2, n2, t3, n3, t4, n4, t5, \
                                         n5)                                 \
  enum Field : size_t {                                                      \
    n1 = 0,                                                                  \
    n2,                                                                      \
    n3,                                                                      \
    n4,                                                                      \
    n5,                                                                      \
  };                                                                         \
  static constexpr const char* kName[] = {                                   \
      #n1, #n2, #n3, #n4, #n5,                                               \
  };                                                                         \
  using tuple = std::tuple<t1, t2, t3, t4, t5>;                              \
                                                                             \
  static constexpr auto kOffsets = MakeOffsetsArray<tuple>();                \
                                                                             \
  template <Field N>                                                         \
  const auto& arg() const {                                                  \
    return *reinterpret_cast<const std::tuple_element_t<N, tuple>*>(         \
        args_buffer + kOffsets[N]);                                          \
  }                                                                          \
  template <Field N>                                                         \
  auto& arg() {                                                              \
    return *reinterpret_cast<std::tuple_element_t<N, tuple>*>(args_buffer +  \
                                                              kOffsets[N]);  \
  }                                                                          \
  static void UnusedForWarningSuppresssion()

struct InitRange : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   size,
                                   reg::OutputRef<reg::Range>,
                                   dest_register,
                                   uint32_t,
                                   pad2,
                                   uint32_t,
                                   pad3,
                                   uint32_t,
                                   pad4);
};
struct RangeToIndexVector : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(reg::InputRef<reg::Range>,
                                   source_register,
                                   reg::OutputRef<reg::Indices>,
                                   dest_register,
                                   uint32_t,
                                   pad2,
                                   uint32_t,
                                   pad3,
                                   uint32_t,
                                   pad4);
};
struct IdRangeFilterBase : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   col,
                                   constraint::ValueRef,
                                   cval_ref,
                                   reg::InputRef<reg::Range>,
                                   source_register,
                                   reg::UpdateRef<reg::Range>,
                                   update_register,
                                   uint32_t,
                                   pad4);
};
template <RangeFilterOp>
struct IdRangeFilter : IdRangeFilterBase {};
struct SetIdRangeFilterBase : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   col,
                                   constraint::ValueRef,
                                   cval_ref,
                                   reg::InputRef<reg::Range>,
                                   source_register,
                                   reg::OutputRef<reg::Range>,
                                   update_register,
                                   uint32_t,
                                   pad4);
};
template <RangeFilterOp>
struct SetIdRangeFilter : SetIdRangeFilterBase {};
struct NumericSortRangeFilterBase : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   col,
                                   constraint::ValueRef,
                                   cval_ref,
                                   reg::InputRef<reg::Range>,
                                   source_register,
                                   reg::OutputRef<reg::Range>,
                                   update_register,
                                   uint32_t,
                                   pad4);
};
template <typename T, RangeFilterOp>
struct NumericSortRangeFilter : NumericSortRangeFilterBase {};
struct StringSortRangeFilterBase : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   col,
                                   constraint::ValueRef,
                                   cval_ref,
                                   reg::InputRef<reg::Range>,
                                   source_register,
                                   reg::OutputRef<reg::Range>,
                                   update_register,
                                   uint32_t,
                                   pad4);
};
template <RangeFilterOp>
struct StringSortRangeFilter : StringSortRangeFilterBase {};
struct IdFilterBase : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   col,
                                   constraint::ValueRef,
                                   cval_ref,
                                   reg::InputRef<reg::Indices>,
                                   source_register,
                                   reg::UpdateRef<reg::Indices>,
                                   update_register,
                                   uint32_t,
                                   pad4);
};
template <NumericFilterOp>
struct IdFilter : IdFilterBase {};
struct NumericFilterBase : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   col,
                                   constraint::ValueRef,
                                   cval_ref,
                                   reg::InputRef<reg::Indices>,
                                   source_register,
                                   reg::UpdateRef<reg::Indices>,
                                   update_register,
                                   uint32_t,
                                   pad4);
};
template <typename, NumericFilterOp>
struct NumericFilter : NumericFilterBase {};
struct PrefixPopcount : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   col,
                                   reg::OutputRef<reg::PrefixPopcount>,
                                   dest_register,
                                   uint32_t,
                                   pad2,
                                   uint32_t,
                                   pad3,
                                   uint32_t,
                                   pad4);
};
struct SparseNull : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   col,
                                   reg::InputRef<reg::PrefixPopcount>,
                                   popcount_register,
                                   reg::InputRef<reg::Indices>,
                                   source_register,
                                   reg::OutputRef<reg::Indices>,
                                   dest_register,
                                   uint32_t,
                                   pad4);
};
struct NullFilterBase : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   col,
                                   reg::InputRef<reg::Indices>,
                                   source_register,
                                   reg::OutputRef<reg::Indices>,
                                   dest_register,
                                   uint32_t,
                                   pad3,
                                   uint32_t,
                                   pad4);
};
template <NullFilterOp>
struct NullFilter : NullFilterBase {};
struct CopyAndFill : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(reg::InputRef<reg::Indices>,
                                   source_register,
                                   reg::OutputRef<reg::Indices>,
                                   dest_register,
                                   uint32_t,
                                   stride,
                                   uint32_t,
                                   pad3,
                                   uint32_t,
                                   pad4);
};
struct StrideSparseNull : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   col,
                                   reg::InputRef<reg::PrefixPopcount>,
                                   popcount_register,
                                   reg::OutputRef<reg::Indices>,
                                   update_register,
                                   uint32_t,
                                   offset,
                                   uint32_t,
                                   stride);
};
struct StrideDenseNull : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   col,
                                   reg::InputRef<reg::Indices>,
                                   update_register,
                                   uint32_t,
                                   offset,
                                   uint32_t,
                                   stride,
                                   uint32_t,
                                   pad4);
};
struct ClearRegister : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(reg::OutputRef<reg::Empty>,
                                   dest_register,
                                   uint32_t,
                                   pad1,
                                   uint32_t,
                                   pad2,
                                   uint32_t,
                                   pad3,
                                   uint32_t,
                                   pad4);
};
struct ClearIndices : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(reg::UpdateRef<reg::Indices>,
                                   update_register,
                                   uint32_t,
                                   pad1,
                                   uint32_t,
                                   pad2,
                                   uint32_t,
                                   pad3,
                                   uint32_t,
                                   pad4);
};
struct StringFilterBase : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL(uint32_t,
                                   col,
                                   constraint::ValueRef,
                                   cval_ref,
                                   reg::InputRef<reg::Indices>,
                                   source_register,
                                   reg::OutputRef<reg::Indices>,
                                   update_register,
                                   uint32_t,
                                   pad4);
};
template <StringFilterOp>
struct StringFilter : StringFilterBase {};

// X(IdRangeFilter<RangeFilterOp::kEqual>)
// X(IdRangeFilter<RangeFilterOp::kLowerBound>)
// X(IdRangeFilter<RangeFilterOp::kUpperBound>)
// X(SetIdRangeFilter<RangeFilterOp::kEqual>)
// X(SetIdRangeFilter<RangeFilterOp::kLowerBound>)
// X(SetIdRangeFilter<RangeFilterOp::kUpperBound>)
// X(NumericSortRangeFilter<uint32_t, RangeFilterOp::kEqual>)
// X(NumericSortRangeFilter<uint32_t, RangeFilterOp::kLowerBound>)
// X(NumericSortRangeFilter<uint32_t, RangeFilterOp::kUpperBound>)
// X(NumericSortRangeFilter<int32_t, RangeFilterOp::kEqual>)
// X(NumericSortRangeFilter<int32_t, RangeFilterOp::kLowerBound>)
// X(NumericSortRangeFilter<int32_t, RangeFilterOp::kUpperBound>)
// X(NumericSortRangeFilter<int64_t, RangeFilterOp::kEqual>)
// X(NumericSortRangeFilter<int64_t, RangeFilterOp::kLowerBound>)
// X(NumericSortRangeFilter<int64_t, RangeFilterOp::kUpperBound>)
// X(NumericSortRangeFilter<double, RangeFilterOp::kEqual>)
// X(NumericSortRangeFilter<double, RangeFilterOp::kLowerBound>)
// X(NumericSortRangeFilter<double, RangeFilterOp::kUpperBound>)
// X(StringSortRangeFilter<RangeFilterOp::kEqual>)
// X(StringSortRangeFilter<RangeFilterOp::kLowerBound>)
// X(StringSortRangeFilter<RangeFilterOp::kUpperBound>)

#define PERFETTO_DATAFRAME_BYTECODE_LIST(X)        \
  X(InitRange)                                     \
  X(RangeToIndexVector)                            \
  X(IdFilter<NumericFilterOp::kEq>)                \
  X(IdFilter<NumericFilterOp::kNe>)                \
  X(IdFilter<NumericFilterOp::kLt>)                \
  X(IdFilter<NumericFilterOp::kLe>)                \
  X(IdFilter<NumericFilterOp::kGt>)                \
  X(IdFilter<NumericFilterOp::kGe>)                \
  X(NumericFilter<uint32_t, NumericFilterOp::kEq>) \
  X(NumericFilter<uint32_t, NumericFilterOp::kNe>) \
  X(NumericFilter<uint32_t, NumericFilterOp::kLt>) \
  X(NumericFilter<uint32_t, NumericFilterOp::kLe>) \
  X(NumericFilter<uint32_t, NumericFilterOp::kGt>) \
  X(NumericFilter<uint32_t, NumericFilterOp::kGe>) \
  X(NumericFilter<int32_t, NumericFilterOp::kEq>)  \
  X(NumericFilter<int32_t, NumericFilterOp::kNe>)  \
  X(NumericFilter<int32_t, NumericFilterOp::kLt>)  \
  X(NumericFilter<int32_t, NumericFilterOp::kLe>)  \
  X(NumericFilter<int32_t, NumericFilterOp::kGt>)  \
  X(NumericFilter<int32_t, NumericFilterOp::kGe>)  \
  X(NumericFilter<int64_t, NumericFilterOp::kEq>)  \
  X(NumericFilter<int64_t, NumericFilterOp::kNe>)  \
  X(NumericFilter<int64_t, NumericFilterOp::kLt>)  \
  X(NumericFilter<int64_t, NumericFilterOp::kLe>)  \
  X(NumericFilter<int64_t, NumericFilterOp::kGt>)  \
  X(NumericFilter<int64_t, NumericFilterOp::kGe>)  \
  X(NumericFilter<double, NumericFilterOp::kEq>)   \
  X(NumericFilter<double, NumericFilterOp::kNe>)   \
  X(NumericFilter<double, NumericFilterOp::kLt>)   \
  X(NumericFilter<double, NumericFilterOp::kLe>)   \
  X(NumericFilter<double, NumericFilterOp::kGt>)   \
  X(NumericFilter<double, NumericFilterOp::kGe>)   \
  X(PrefixPopcount)                                \
  X(SparseNull)                                    \
  X(NullFilter<NullFilterOp::kIsNotNull>)          \
  X(NullFilter<NullFilterOp::kIsNull>)             \
  X(CopyAndFill)                                   \
  X(StrideSparseNull)                              \
  X(StrideDenseNull)                               \
  X(ClearRegister)                                 \
  X(ClearIndices)                                  \
  X(StringFilter<StringFilterOp::kEq>)             \
  X(StringFilter<StringFilterOp::kNe>)             \
  X(StringFilter<StringFilterOp::kLt>)             \
  X(StringFilter<StringFilterOp::kLe>)             \
  X(StringFilter<StringFilterOp::kGt>)             \
  X(StringFilter<StringFilterOp::kGe>)             \
  X(StringFilter<StringFilterOp::kGlob>)           \
  X(StringFilter<StringFilterOp::kRegex>)

#define PERFETTO_DATAFRAME_BYTECODE_VARIANT(...) __VA_ARGS__,

using BytecodeVariant = std::variant<PERFETTO_DATAFRAME_BYTECODE_LIST(
    PERFETTO_DATAFRAME_BYTECODE_VARIANT) std::monostate>;

using BytecodeVector = base::SmallVector<Bytecode, 16>;

inline std::string ToString(uint32_t value) {
  return std::to_string(value);
}

template <typename T>
inline std::string ToString(const reg::RefBase& value) {
  std::string res;
  res.append("reg::Ref(");
  res.append(std::to_string(value.index));
  res.append(")");
  return res;
}

inline std::string ToString(NumericFilterOp value) {
  return ToString(static_cast<uint32_t>(value));
}

inline std::string ToString(StringFilterOp value) {
  return ToString(static_cast<uint32_t>(value));
}

inline std::string ToString(NullFilterOp value) {
  return ToString(static_cast<uint32_t>(value));
}

//     std::string ToString() const {                                          \
//       std::string res;                                                      \
//       res.append(options::OptionToString(options::x));                      \
//       res.append("[");                                                      \
//       res.append(#n0 "=");                                                  \
//       res.append(bytecode::ToString(n0()));                                  \
//       res.append(", " #n1 "=");                                             \
//       res.append(bytecode::ToString(n1()));                                  \
//       res.append(", " #n2 "=");                                             \
//       res.append(bytecode::ToString(n2()));                                  \
//       res.append(", " #n3 "=");                                             \
//       res.append(bytecode::ToString(n3()));                                  \
//       res.append(", " #n4 "=");                                             \
//       res.append(bytecode::ToString(n4()));                                  \
//       res.append("]");                                                      \
//       return res;                                                           \
//     }                                                                       \
// inline std::string ToString(Bytecode op) {
// #define PERFETTO_DATAFRAME_BYTECODE_CASE_TO_STRING(x, ...) \
//   case options::x:                                         \
//     return x{op}.ToString();
//   switch (op.option) {
//     PERFETTO_DATAFRAME_OPCODE(PERFETTO_DATAFRAME_OPCODE_CASE_TO_STRING)
//   }
//   PERFETTO_FATAL("For GCC");
// }

// template <typename T>
// PERFETTO_ALWAYS_INLINE reg::Indices InitAndSortedRangeImpl(
//     const bytecode::InitAndSortedRangeBase& ibs) {
//   using B = bytecode::InitAndSortedRangeBase;
//   const Column& col = columns_[ibs.arg<B::col>()];
//   const Storage& storage = col.storage;
//   if constexpr (std::is_same_v<T, StringPool::Id>) {
//     return InitAndSortedRangeT<StringPool::Id, const char*>(
//         ibs, storage.udata<Storage::String>(),
//         StringComparator<StringFilterOp::kLt>{spool_},
//         StringLessInvert{spool_});
//   } else if constexpr (std::is_same_v<T, Storage::Id>) {
//     // TODO(lalitm): this is a bit of a hack. We should probably have a
//     // separate opcode for this.
//     return InitAndSortedRangeT<uint32_t>(ibs, nullptr);
//   } else {
//     return InitAndSortedRangeT(ibs, storage.udata<Storage::Numeric<T>>());
//   }
// }

// template <typename P, typename V = P, typename LB = std::less<P>,
//           typename UB = std::less<P>>
// PERFETTO_ALWAYS_INLINE reg::Indices InitAndSortedRangeT(
//     const bytecode::InitAndSortedRangeBase& ibs, const P* data, LB lb =
//     LB(), UB ub = UB()) {
//   using B = bytecode::InitAndSortedRangeBase;
//   const P* start = data;
//   const P* end = data + ibs.arg<B::row_count>();
//   V less_value;
//   const auto& params = ibs.arg<B::params>();
//   if (params.less_value_index != std::numeric_limits<uint8_t>::max()) {
//     const auto& value = input_[params.less_value_index];
//     if (!ValueConvert(value, less_value)) {
//       return reg::Indices{index_memory_.begin(), index_memory_.begin()};
//     }
//     if (params.is_equal_for_less) {
//       end = std::upper_bound(start, end, less_value, ub);
//     } else {
//       end = std::lower_bound(start, end, less_value, lb);
//     }
//   }
//   if (params.gtr_value_index != std::numeric_limits<uint8_t>::max()) {
//     V gtr_val;
//     if (params.less_value_index == params.gtr_value_index) {
//       gtr_val = less_value;
//     } else {
//       const auto& value = input_[params.gtr_value_index];
//       if (!ValueConvert(value, gtr_val)) {
//         return reg::Indices{index_memory_.begin(), index_memory_.begin()};
//       }
//     }
//     if (params.is_equal_for_gtr) {
//       start = std::lower_bound(start, end, gtr_val, lb);
//     } else {
//       start = std::upper_bound(start, end, gtr_val, ub);
//     }
//   }
//   reg::Indices res{index_memory_.begin(),
//                    index_memory_.begin() + (end - start)};
//   std::iota(res.b, res.e, start - data);
//   return res;
// }

}  // namespace bytecode

namespace comparators {

template <StringFilterOp op>
struct StringComparator {
  bool operator()(StringPool::Id lhs, NullTermStringView rhs) const {
    if constexpr (op == StringFilterOp::kLt) {
      return pool_->Get(lhs) < rhs;
    } else if constexpr (op == StringFilterOp::kLe) {
      return pool_->Get(lhs) <= rhs;
    } else if constexpr (op == StringFilterOp::kGt) {
      return pool_->Get(lhs) > rhs;
    } else if constexpr (op == StringFilterOp::kGe) {
      return pool_->Get(lhs) >= rhs;
    } else {
      static_assert(false);
    }
  }
  const StringPool* pool_;
};
struct StringLessInvert {
  bool operator()(NullTermStringView lhs, StringPool::Id rhs) const {
    return lhs < pool_->Get(rhs);
  }
  const StringPool* pool_;
};
struct Glob {
  bool operator()(StringPool::Id lhs, const util::GlobMatcher& matcher) const {
    return matcher.Matches(pool_->Get(lhs));
  }
  const StringPool* pool_;
};
struct GlobFullStringPool {
  bool operator()(StringPool::Id lhs, const BitVector& matches) const {
    return matches[lhs.raw_id()];
  }
};
struct Regex {
  bool operator()(StringPool::Id lhs, const regex::Regex& pattern) const {
    return pattern.Search(pool_->Get(lhs).c_str());
  }
  const StringPool* pool_;
};
template <typename T, NumericFilterOp op>
auto NumericComparator() {
  if constexpr (op == NumericFilterOp::kEq) {
    return std::equal_to<T>();
  } else if constexpr (op == NumericFilterOp::kNe) {
    return std::not_equal_to<T>();
  } else if constexpr (op == NumericFilterOp::kLt) {
    return std::less<T>();
  } else if constexpr (op == NumericFilterOp::kLe) {
    return std::less_equal<T>();
  } else if constexpr (op == NumericFilterOp::kGt) {
    return std::greater<T>();
  } else if constexpr (op == NumericFilterOp::kGe) {
    return std::greater_equal<T>();
  } else {
    static_assert(false);
  }
}

}  // namespace comparators

struct QueryPlan {
  struct Init {
    uint32_t constraint_value_count = 0;
    reg::InputRef<reg::Indices> output_register;
    std::array<uint32_t, 16> col_to_output_offset;
    uint32_t output_per_row = 0;
    uint32_t index_memory_size = 0;
  };
  static_assert(std::is_trivially_copyable_v<Init>);
  static_assert(std::is_trivially_destructible_v<Init>);

  std::string Serialize() const {
    size_t size = sizeof(size_t) +
                  bytecode.size() * sizeof(bytecode::Bytecode) + sizeof(init);
    std::string res(size, '\0');
    char* p = res.data();
    size_t bytecode_size = bytecode.size();
    memcpy(p, &bytecode_size, sizeof(bytecode_size));
    p += sizeof(bytecode_size);
    memcpy(p, bytecode.data(), bytecode_size * sizeof(bytecode::Bytecode));
    p += bytecode.size() * sizeof(bytecode::Bytecode);
    memcpy(p, &init, sizeof(init));
    p += sizeof(init);
    PERFETTO_CHECK(p == res.data() + res.size());
    return base::Base64Encode(base::StringView(res));
  }

  static QueryPlan Deserialize(std::string_view serialized) {
    QueryPlan res;
    std::optional<std::string> raw_data = base::Base64Decode(
        base::StringView(serialized.data(), serialized.size()));
    PERFETTO_CHECK(raw_data);
    const char* p = raw_data->data();
    size_t bytecode_size;
    memcpy(&bytecode_size, p, sizeof(bytecode_size));
    p += sizeof(bytecode_size);
    for (uint32_t i = 0; i < bytecode_size; ++i) {
      res.bytecode.emplace_back();
    }
    memcpy(res.bytecode.data(), p, bytecode_size * sizeof(bytecode::Bytecode));
    p += bytecode_size * sizeof(bytecode::Bytecode);
    memcpy(&res.init, p, sizeof(res.init));
    p += sizeof(res.init);
    PERFETTO_CHECK(p == raw_data->data() + raw_data->size());
    return res;
  }

  bytecode::BytecodeVector bytecode;
  Init init;
};

struct Column {
  ColumnSchema schema;
  std::string name;
  Storage storage;
  Overlay overlay;
};

class Interpreter {
 public:
  Interpreter(bytecode::BytecodeVector bytecode,
              uint32_t index_memory_size,
              uint32_t constraint_value_count,
              const Column* columns,
              const StringPool* spool)
      : bytecode_(std::move(bytecode)),
        index_memory_(Slab<uint32_t>::Alloc(index_memory_size)),
        constraint_value_count_(constraint_value_count),
        columns_(columns),
        spool_(spool) {}

  // Not movable because it's a very large object and the move cost would be
  // high. Prefer constructing in place.
  Interpreter(Interpreter&&) = delete;
  Interpreter& operator=(Interpreter&&) = delete;

#define PERFETTO_DATAFRAME_BYTECODE_CASE_FN(...)      \
  case base::variant_index<bytecode::BytecodeVariant, \
                           bytecode::__VA_ARGS__>():  \
    __VA_ARGS__(bytecode::__VA_ARGS__{bytecode});     \
    break;

  const reg::Indices& Execute(reg::InputRef<reg::Indices> output_register) {
    for (const auto& bytecode : bytecode_) {
      switch (bytecode.option) {
        PERFETTO_DATAFRAME_BYTECODE_LIST(PERFETTO_DATAFRAME_BYTECODE_CASE_FN)
        default:
          PERFETTO_ASSUME(false);
      }
    }
    return Reg(output_register);
  }

  std::pair<ConstraintValue*, ConstraintValue*> GetConstraintValues() {
    return {constraint_values_.data(),
            constraint_values_.data() + constraint_value_count_};
  }

  const Column* columns() const { return columns_; }

 private:
  PERFETTO_ALWAYS_INLINE void InitRange(const bytecode::InitRange& init) {
    using B = bytecode::InitRange;
    WriteReg(init.arg<B::dest_register>(), reg::Range{0, init.arg<B::size>()});
  }

  PERFETTO_ALWAYS_INLINE void RangeToIndexVector(
      const bytecode::RangeToIndexVector& range_to_iv) {
    using B = bytecode::RangeToIndexVector;
    const auto& source = Reg(range_to_iv.arg<B::source_register>());
    reg::Indices range{index_memory_.begin(),
                       index_memory_.begin() + source.size()};
    std::iota(range.b, range.e, source.b);
    WriteReg(range_to_iv.arg<B::dest_register>(), std::move(range));
  }

  // PERFETTO_ALWAYS_INLINE void InitAndSetIdEq(
  //     const bytecode::InitAndSetIdEq& id_eq) {
  //   using B = bytecode::InitAndSetIdEq;

  //   const auto& value = Reg<ConstraintValue>(id_eq.arg<B::value_register>());
  //   uint32_t val;
  //   reg::Indices res{index_memory_.begin(), index_memory_.begin()};
  //   if (!PERFETTO_UNLIKELY(
  //           NumericValueConvert<NumericFilterOp::kEq>(value, val, res))) {
  //     WriteReg(id_eq.arg<B::dest_register>()) = res;
  //     return;
  //   }
  //   const auto& col = columns_[id_eq.arg<B::col>()];
  //   const auto& storage = col.storage.uget<Storage::Numeric<uint32_t>>();
  //   auto* start = std::min(storage.begin() + val, storage.end());
  //   auto* it = start;
  //   for (; it != storage.end(); ++it) {
  //     if (*it != val) {
  //       break;
  //     }
  //   }
  //   res.e = index_memory_.begin() + (it - start);
  //   std::iota(res.b, res.e, start - storage.begin());
  //   WriteReg(id_eq.arg<B::dest_register>()) = res;
  // }

  PERFETTO_ALWAYS_INLINE void ClearRegister(
      const bytecode::ClearRegister& clear) {
    using B = bytecode::ClearRegister;
    WriteReg(clear.arg<B::dest_register>(), reg::Empty{});
  }

  template <typename T, NumericFilterOp op>
  PERFETTO_ALWAYS_INLINE void NumericFilter(
      const bytecode::NumericFilterBase& nf) {
    using B = bytecode::NumericFilter<T, op>;
    auto& dest = Reg(nf.arg<B::update_register>());
    const auto& value = Cval(nf.arg<B::cval_ref>());
    T val;
    if (!PERFETTO_UNLIKELY(NumericValueConvert<op>(value, val, dest))) {
      return;
    }
    const auto& source = Reg(nf.arg<B::source_register>());
    const Storage& storage = columns_[nf.arg<B::col>()].storage;
    dest.e = Filter(storage.udata<Storage::Numeric<T>>(), source, dest.b, val,
                    comparators::NumericComparator<T, op>());
  }

  template <NumericFilterOp op>
  PERFETTO_ALWAYS_INLINE void IdFilter(const bytecode::IdFilterBase& idf) {
    using B = bytecode::IdFilterBase;
    auto& dest = Reg(idf.arg<B::update_register>());
    const auto& value = Cval(idf.arg<B::cval_ref>());
    uint32_t val;
    if (!PERFETTO_UNLIKELY(NumericValueConvert<op>(value, val, dest))) {
      return;
    }
    const auto& source = Reg(idf.arg<B::source_register>());
    dest.e = IdFilter(source, dest.b, val,
                      comparators::NumericComparator<uint32_t, op>());
  }

  template <typename Comparator, typename V, typename I>
  [[nodiscard]] PERFETTO_ALWAYS_INLINE static uint32_t* Filter(
      const I* data,
      const reg::Indices& input,
      uint32_t* o_start,
      const V& value,
      const Comparator& comparator) {
    uint32_t* o_read = o_start;
    uint32_t* o_write = o_start;
    for (uint32_t* it = input.b; it != input.e; ++it, ++o_read) {
      *o_write = *o_read;
      o_write += comparator(data[*it], value);
    }
    return o_write;
  }

  template <typename Comparator>
  [[nodiscard]] PERFETTO_ALWAYS_INLINE static uint32_t* IdFilter(
      const reg::Indices& input,
      uint32_t* o_start,
      uint32_t value,
      Comparator comparator) {
    uint32_t* o_read = o_start;
    uint32_t* o_write = o_start;
    for (uint32_t* it = input.b; it != input.e; ++it, ++o_read) {
      *o_write = *o_read;
      o_write += comparator(*it, value);
    }
    return o_write;
  }

  template <NumericFilterOp op, typename T>
  [[nodiscard]] PERFETTO_ALWAYS_INLINE static bool NumericValueConvert(
      const ConstraintValue& value,
      T& out,
      reg::Indices& indices) {
    if constexpr (std::is_same_v<T, double>) {
      return DoubleValueConvert<op>(value, out, indices);
    } else if constexpr (std::is_integral_v<T>) {
      return IntegerValueConvert<T, op>(value, out, indices);
    } else {
      static_assert(false);
    }
  }

  template <NumericFilterOp op>
  [[nodiscard]] PERFETTO_ALWAYS_INLINE static bool DoubleValueConvert(
      const ConstraintValue& value,
      double& out,
      reg::Indices& indices) {
    size_t index = value.index();
    if (PERFETTO_LIKELY(index ==
                        base::variant_index<ConstraintValue, double>())) {
      out = base::unchecked_get<double>(value);
      return true;
    }
    if (PERFETTO_LIKELY(index ==
                        base::variant_index<ConstraintValue, int64_t>())) {
      int64_t i = base::unchecked_get<int64_t>(value);
      auto iad = static_cast<double>(i);
      int64_t iad_int = static_cast<int64_t>(iad);
      if (i == iad_int) {
        out = iad;
        return true;
      }
      if constexpr (op == NumericFilterOp::kLt || op == NumericFilterOp::kGe) {
        out = iad_int > i ? iad
                          : std::nextafter(
                                iad, std::numeric_limits<double>::infinity());
        return true;
      } else if constexpr (op == NumericFilterOp::kLe ||
                           op == NumericFilterOp::kGt) {
        out = iad_int < i ? iad
                          : std::nextafter(
                                iad, -std::numeric_limits<double>::infinity());
        return true;
      } else if constexpr (op == NumericFilterOp::kEq) {
        indices.e = indices.b;
      } else if constexpr (op == NumericFilterOp::kNe) {
        // Do nothing.
      } else {
        static_assert(false);
      }
      return false;
    }
    return NumericConvertNonNumericValue<op>(index, indices);
  }

  template <typename T, double (*fn)(double)>
  PERFETTO_ALWAYS_INLINE static bool DoubleToInt(bool no_data,
                                                 bool all_data,
                                                 double d,
                                                 reg::Indices& indices,
                                                 T& out) {
    if (no_data) {
      indices.e = indices.b;
      return false;
    }
    if (all_data) {
      return false;
    }
    out = static_cast<T>(std::floor(d));
    return true;
  }

  template <typename T, NumericFilterOp op>
  [[nodiscard]] PERFETTO_ALWAYS_INLINE static bool IntegerValueConvert(
      const ConstraintValue& value,
      T& out,
      reg::Indices& indices) {
    size_t index = value.index();
    if (PERFETTO_LIKELY(index ==
                        base::variant_index<ConstraintValue, int64_t>())) {
      int64_t res = base::unchecked_get<int64_t>(value);
      bool is_small = res < std::numeric_limits<T>::min();
      bool is_big = res > std::numeric_limits<T>::max();
      if (PERFETTO_UNLIKELY(is_small || is_big)) {
        if constexpr (op == NumericFilterOp::kLt ||
                      op == NumericFilterOp::kLe) {
          if (is_small) {
            indices.e = indices.b;
          }
        } else if constexpr (op == NumericFilterOp::kGt ||
                             op == NumericFilterOp::kGe) {
          if (is_big) {
            indices.e = indices.b;
          }
        } else if constexpr (op == NumericFilterOp::kEq) {
          indices.e = indices.b;
        } else if constexpr (op == NumericFilterOp::kNe) {
          // Do nothing.
        } else {
          static_assert(false);
        }
        return false;
      }
      out = static_cast<T>(res);
      return true;
    }
    if (PERFETTO_LIKELY(index ==
                        base::variant_index<ConstraintValue, double>())) {
      double d = base::unchecked_get<double>(value);
      // We use the constants directly instead of using numeric_limits for
      // int64_t as the casts introduces rounding in the doubles as a double
      // cannot exactly represent int64::max().
      constexpr double kMin = std::is_same_v<T, int64_t>
                                  ? -9223372036854775808.0
                                  : std::numeric_limits<T>::min();
      constexpr double kMax = std::is_same_v<T, int64_t>
                                  ? 9223372036854775808.0
                                  : std::numeric_limits<T>::max();

      // NaNs always compare false to any value (including other NaNs),
      // regardless of the operator.
      if (PERFETTO_UNLIKELY(std::isnan(d))) {
        indices.e = indices.b;
        return false;
      }

      bool is_small = d < kMin;
      bool is_big = d > kMax;
      if (PERFETTO_LIKELY(d == trunc(d) && !is_small && !is_big)) {
        out = static_cast<T>(d);
        return true;
      }
      if constexpr (op == NumericFilterOp::kLt) {
        return DoubleToInt<T, std::ceil>(is_small, is_big, d, indices, out);
      } else if constexpr (op == NumericFilterOp::kLe) {
        return DoubleToInt<T, std::floor>(is_small, is_big, d, indices, out);
      } else if constexpr (op == NumericFilterOp::kGt) {
        return DoubleToInt<T, std::ceil>(is_big, is_small, d, indices, out);
      } else if constexpr (op == NumericFilterOp::kGe) {
        return DoubleToInt<T, std::floor>(is_big, is_small, d, indices, out);
      } else if constexpr (op == NumericFilterOp::kEq) {
        indices.e = indices.b;
      } else if constexpr (op == NumericFilterOp::kNe) {
        // Do nothing.
      } else {
        static_assert(false);
      }
      return false;
    }
    return NumericConvertNonNumericValue<op>(index, indices);
  }

  template <NumericFilterOp op>
  PERFETTO_ALWAYS_INLINE static bool NumericConvertNonNumericValue(
      size_t index,
      reg::Indices& indices) {
    if (index == base::variant_index<ConstraintValue, const char*>()) {
      if constexpr (op == NumericFilterOp::kEq || op == NumericFilterOp::kGe ||
                    op == NumericFilterOp::kGt) {
        indices.e = indices.b;
      }
    } else {
      // The fact there are no more if conditions here assume that there are
      // only 4 types in the variant.
      static_assert(std::variant_size_v<ConstraintValue> ==
                    std::tuple_size_v<
                        std::tuple<double, int64_t, const char*, nullptr_t>>);

      // Nulls always compare false to any value (including other nulls),
      // regardless of the operator.
      indices.e = indices.b;
    }
    return false;
  }

  PERFETTO_ALWAYS_INLINE static bool StringConvertValue(
      const ConstraintValue& value,
      reg::Indices& indices,
      const char*& out) {
    size_t index = value.index();
    if (PERFETTO_LIKELY(index ==
                        base::variant_index<ConstraintValue, const char*>())) {
      out = base::unchecked_get<const char*>(value);
      return true;
    }
    indices.e = indices.b;
    return false;
  }

  template <NullFilterOp op>
  PERFETTO_ALWAYS_INLINE void NullFilter(
      const bytecode::NullFilterBase& filter) {
    using B = bytecode::NullFilter<op>;
    const auto& overlay = columns_[filter.arg<B::col>()].overlay;
    const auto& source = Reg(filter.arg<B::source_register>());
    auto* dest = MaybeReg(filter.arg<B::dest_register>());

    auto* dest_begin = dest ? dest->b : source.e;
    uint32_t* dest_end;
    if constexpr (op == NullFilterOp::kIsNotNull) {
      dest_end = overlay.GetNullBitVector()->template PackLeft<false>(
          source.b, source.e, dest_begin);
    } else {
      dest_end = overlay.GetNullBitVector()->template PackLeft<true>(
          source.b, source.e, dest_begin);
    }
    WriteReg(filter.arg<B::dest_register>(),
             reg::Indices{dest_begin, dest_end});
  }

  PERFETTO_ALWAYS_INLINE void PrefixPopcount(
      const bytecode::PrefixPopcount& popcount) {
    using B = bytecode::PrefixPopcount;
    if (auto* reg =
            MaybeReg<reg::PrefixPopcount>(popcount.arg<B::dest_register>());
        reg && reg->col == popcount.arg<B::col>()) {
      return;
    }
    const auto& overlay = columns_[popcount.arg<B::col>()].overlay;
    WriteReg(popcount.arg<B::dest_register>(),
             reg::PrefixPopcount{popcount.arg<B::col>(),
                                 overlay.GetNullBitVector()->PrefixPopcount()});
  }

  PERFETTO_ALWAYS_INLINE void SparseNull(const bytecode::SparseNull& tr) {
    using B = bytecode::SparseNull;
    const BitVector& bv =
        *columns_[tr.arg<B::col>()].overlay.uget<Overlay::SparseNull>();

    auto source = Reg(tr.arg<B::source_register>());
    auto* dest = MaybeReg(tr.arg<B::dest_register>());
    uint32_t* dest_begin = dest ? dest->b : source.e;
    uint32_t* out = dest_begin;

    const auto& popcnt =
        *Reg<reg::PrefixPopcount>(tr.arg<B::popcount_register>());
    for (uint32_t* it = source.b; it != source.e; ++it) {
      uint32_t s = *it;
      *out++ =
          static_cast<uint32_t>(popcnt[s / 64] + bv.set_bits_until_in_word(s));
    }
    WriteReg(tr.arg<B::dest_register>(), reg::Indices{dest_begin, out});
  }

  PERFETTO_ALWAYS_INLINE void CopyAndFill(const bytecode::CopyAndFill& tr) {
    using B = bytecode::CopyAndFill;
    const auto& source = Reg(tr.arg<B::source_register>());
    auto size = static_cast<uint32_t>(source.size());
    uint32_t pos = (size - 1) * tr.arg<B::stride>();
    for (uint32_t* it = source.e - 1; it >= source.b; --it) {
      index_memory_[pos] = *it;
      pos -= tr.arg<B::stride>();
    }
    WriteReg(tr.arg<B::dest_register>(),
             reg::Indices{index_memory_.begin(),
                          index_memory_.begin() +
                              static_cast<size_t>(size * tr.arg<B::stride>())});
  }

  PERFETTO_ALWAYS_INLINE void StrideSparseNull(
      const bytecode::StrideSparseNull& tr) {
    using B = bytecode::StrideSparseNull;
    const BitVector& bv =
        *columns_[tr.arg<B::col>()].overlay.GetNullBitVector();
    reg::Indices source = Reg(tr.arg<B::update_register>());
    uint32_t stride = tr.arg<B::stride>();
    uint32_t offset = tr.arg<B::offset>();
    const uint32_t* popcnt =
        *Reg<reg::PrefixPopcount>(tr.arg<B::popcount_register>());
    for (uint32_t* it = source.b; it < source.e; it += stride) {
      uint32_t index = *it;
      if (bv.is_set(index)) {
        it[offset] = static_cast<uint32_t>(popcnt[index / 64] +
                                           bv.set_bits_until_in_word(index));
      } else {
        it[offset] = std::numeric_limits<uint32_t>::max();
      }
    }
  }

  PERFETTO_ALWAYS_INLINE void StrideDenseNull(
      const bytecode::StrideDenseNull& tr) {
    using B = bytecode::StrideDenseNull;
    const BitVector& bv =
        *columns_[tr.arg<B::col>()].overlay.GetNullBitVector();
    reg::Indices source = Reg(tr.arg<B::update_register>());
    uint32_t stride = tr.arg<B::stride>();
    uint32_t offset = tr.arg<B::offset>();
    for (uint32_t* it = source.b; it < source.e; it += stride) {
      it[offset] = bv.is_set(*it) ? *it : std::numeric_limits<uint32_t>::max();
    }
  }

  PERFETTO_ALWAYS_INLINE void ClearIndices(const bytecode::ClearIndices& tr) {
    using B = bytecode::ClearIndices;
    reg::Indices& indices = Reg(tr.arg<B::update_register>());
    indices.e = indices.b;
  }

  template <StringFilterOp op>
  PERFETTO_ALWAYS_INLINE void StringFilter(
      const bytecode::StringFilterBase& tr) {
    using B = bytecode::StringFilterBase;
    auto& dest = Reg(tr.arg<B::update_register>());
    const auto& value = Cval(tr.arg<B::cval_ref>());
    const char* val;
    if (!PERFETTO_UNLIKELY(StringConvertValue(value, dest, val))) {
      return;
    }
    const auto& source = Reg(tr.arg<B::source_register>());
    const StringPool::Id* ptr =
        columns_[tr.arg<B::col>()].storage.udata<Storage::String>();
    dest.e = FilterStringOp<op>(ptr, source, dest.b, val);
  }

  template <StringFilterOp op>
  PERFETTO_ALWAYS_INLINE uint32_t* FilterStringOp(const StringPool::Id* data,
                                                  const reg::Indices& input,
                                                  uint32_t* output,
                                                  const char* val) {
    if constexpr (op == StringFilterOp::kEq) {
      return StringFilterEq(data, input, output, val);
    } else if constexpr (op == StringFilterOp::kNe) {
      return StringFilterNe(data, input, output, val);
    } else if constexpr (op == StringFilterOp::kGlob) {
      return StringFilterGlob(data, input, output, val);
    } else if constexpr (op == StringFilterOp::kRegex) {
      return StringFilterRegex(data, input, output, val);
    } else {
      return Filter(data, input, output, NullTermStringView(val),
                    comparators::StringComparator<op>{spool_});
    }
  }

  PERFETTO_ALWAYS_INLINE uint32_t* StringFilterEq(const StringPool::Id* data,
                                                  const reg::Indices& input,
                                                  uint32_t* output,
                                                  const char* val) {
    std::optional<StringPool::Id> id = spool_->GetId(base::StringView(val));
    if (!id) {
      return output;
    }
    return Filter(reinterpret_cast<const uint32_t*>(data), input, output,
                  id->raw_id(), std::equal_to<uint32_t>());
  }

  PERFETTO_ALWAYS_INLINE uint32_t* StringFilterNe(const StringPool::Id* data,
                                                  const reg::Indices& input,
                                                  uint32_t* output,
                                                  const char* val) {
    std::optional<StringPool::Id> id = spool_->GetId(base::StringView(val));
    if (!id) {
      return output + input.size();
    }
    return Filter(reinterpret_cast<const uint32_t*>(data), input, output,
                  id->raw_id(), std::not_equal_to<uint32_t>());
  }

  PERFETTO_ALWAYS_INLINE uint32_t* StringFilterGlob(const StringPool::Id* data,
                                                    const reg::Indices& input,
                                                    uint32_t* output,
                                                    const char* val) {
    auto matcher = util::GlobMatcher::FromPattern(val);
    // If glob pattern doesn't involve any special characters, the function
    // called should be equality.
    if (matcher.IsEquality()) {
      return StringFilterEq(data, input, output, val);
    }
    // For very big string pools (or small ranges) or pools with large
    // strings run a standard glob function.
    if (input.size() < spool_->size() || spool_->HasLargeString()) {
      return Filter(data, input, output, matcher, comparators::Glob{spool_});
    }
    // TODO(lalitm): the BitVector can be placed in a register removing to
    // need to allocate every time.
    auto matches = BitVector::Alloc(spool_->MaxSmallStringId().raw_id());
    PERFETTO_DCHECK(!spool_->HasLargeString());
    for (auto it = spool_->CreateIterator(); it; ++it) {
      auto id = it.StringId();
      matches.change_assume_unset(id.raw_id(),
                                  matcher.Matches(spool_->Get(id)));
    }
    return Filter(data, input, output, matches,
                  comparators::GlobFullStringPool{});
  }

  PERFETTO_ALWAYS_INLINE uint32_t* StringFilterRegex(const StringPool::Id* data,
                                                     const reg::Indices& input,
                                                     uint32_t* output,
                                                     const char* val) {
    auto regex = regex::Regex::Create(val);
    if (!regex.ok()) {
      return output;
    }
    return Filter(data, input, output, regex.value(),
                  comparators::Regex{spool_});
  }

  template <typename T>
  PERFETTO_ALWAYS_INLINE void WriteReg(reg::OutputRef<T> reg, T value) {
    registers_[reg.index] = value;
  }

  template <typename T>
  PERFETTO_ALWAYS_INLINE T& Reg(reg::OutputRef<T> reg) {
    return base::unchecked_get<T>(registers_[reg.index]);
  }
  template <typename T>
  PERFETTO_ALWAYS_INLINE T& Reg(reg::UpdateRef<T> reg) {
    return base::unchecked_get<T>(registers_[reg.index]);
  }
  template <typename T>
  PERFETTO_ALWAYS_INLINE const T& Reg(reg::InputRef<T> reg) const {
    return base::unchecked_get<T>(registers_[reg.index]);
  }
  template <typename T>
  PERFETTO_ALWAYS_INLINE const T& Reg(reg::UpdateRef<T> reg) const {
    return base::unchecked_get<T>(registers_[reg.index]);
  }
  template <typename T>
  PERFETTO_ALWAYS_INLINE T* MaybeReg(const reg::OutputRef<T>& reg) {
    if (std::holds_alternative<T>(registers_[reg.index])) {
      return &base::unchecked_get<T>(registers_[reg.index]);
    }
    return nullptr;
  }

  PERFETTO_ALWAYS_INLINE const ConstraintValue& Cval(constraint::ValueRef ref) {
    return constraint_values_[ref.index];
  }

  bytecode::BytecodeVector bytecode_;
  std::array<reg::Register, 64> registers_;
  Slab<uint32_t> index_memory_;
  std::array<ConstraintValue, 16> constraint_values_;
  uint32_t constraint_value_count_;
  const Column* columns_;
  const StringPool* spool_;
};

class CursorImpl {
 public:
  CursorImpl(const QueryPlan& plan,
             const Column* columns,
             const StringPool* spool)
      : interpreter_(plan.bytecode,
                     plan.init.index_memory_size,
                     plan.init.constraint_value_count,
                     columns,
                     spool),
        init_(plan.init),
        spool_(spool) {}

  PERFETTO_ALWAYS_INLINE void Execute() {
    const reg::Register& reg = interpreter_.Execute(init_.output_register);
    const auto& indices = base::unchecked_get<reg::Indices>(reg);
    pos_ = indices.b;
    end_ = indices.e;
  }

  PERFETTO_ALWAYS_INLINE auto ConstraintValues() {
    return interpreter_.GetConstraintValues();
  }

  PERFETTO_ALWAYS_INLINE void Next() { pos_ += init_.output_per_row; }

  PERFETTO_ALWAYS_INLINE bool Eof() const { return pos_ == end_; }

  template <typename Visitor>
  void VisitColumn(Visitor& visitor, uint32_t col) {
    const Column& c = interpreter_.columns()[col];
    uint32_t idx = pos_[init_.col_to_output_offset[col]];
    if (idx == std::numeric_limits<uint32_t>::max()) {
      visitor.Column(nullptr);
      return;
    }
    switch (c.schema.type) {
      case ColumnSchema::kId:
        visitor.Column(idx);
        break;
      case ColumnSchema::kUint32:
        visitor.Column(c.storage.udata<Storage::Numeric<uint32_t>>()[idx]);
        break;
      case ColumnSchema::kInt32:
        visitor.Column(c.storage.udata<Storage::Numeric<int32_t>>()[idx]);
        break;
      case ColumnSchema::kInt64:
        visitor.Column(c.storage.udata<Storage::Numeric<int64_t>>()[idx]);
        break;
      case ColumnSchema::kDouble:
        visitor.Column(c.storage.udata<Storage::Numeric<double>>()[idx]);
        break;
      case ColumnSchema::kString:
        visitor.Column(spool_->Get(c.storage.udata<Storage::String>()[idx]));
        break;
    }
  }

 private:
  Interpreter interpreter_;
  QueryPlan::Init init_;
  const StringPool* spool_;

  uint32_t* pos_;
  uint32_t* end_;
};

}  // namespace impl

struct QueryPlan {
 public:
  explicit QueryPlan(impl::QueryPlan impl) : impl_(std::move(impl)) {}

  QueryPlan(QueryPlan&&) = default;
  QueryPlan& operator=(QueryPlan&&) = default;

  std::string Serialize() const { return std::move(impl_).Serialize(); }

 private:
  friend class Dataframe;
  impl::QueryPlan impl_;
};

class Dataframe {
 public:
  struct Cursor {
   public:
    Cursor(const impl::QueryPlan& plan,
           const impl::Column* columns,
           const StringPool* string_pool)
        : impl_(plan, columns, string_pool) {}

    PERFETTO_ALWAYS_INLINE void Execute() { impl_.Execute(); }
    PERFETTO_ALWAYS_INLINE std::pair<ConstraintValue*, ConstraintValue*>
    ConstraintValues() {
      return impl_.ConstraintValues();
    }

    PERFETTO_ALWAYS_INLINE void Next() { impl_.Next(); }
    PERFETTO_ALWAYS_INLINE bool Eof() const { return impl_.Eof(); }
    template <typename Visitor>
    PERFETTO_ALWAYS_INLINE void VisitColumn(Visitor& visitor, uint32_t col) {
      impl_.VisitColumn(visitor, col);
    }

   private:
    impl::CursorImpl impl_;
  };

  Dataframe(const std::vector<ColumnSchema>&, const StringPool* string_pool);

  Dataframe(const Dataframe&) = delete;
  Dataframe& operator=(const Dataframe&) = delete;

  Dataframe(Dataframe&&) = default;
  Dataframe& operator=(Dataframe&&) = default;

  std::optional<QueryPlan> PlanQuery(std::vector<Constraint>& constraints,
                                     uint64_t cols_used);

  PERFETTO_ALWAYS_INLINE bool FromQueryPlan(const QueryPlan& plan,
                                            Cursor* out) {
    new (out) Cursor(plan.impl_, columns_.data(), string_pool_);
    return true;
  }

  bool FromSerializedQueryPlan(std::string_view serialized_plan, Cursor* out) {
    new (out) Cursor(impl::QueryPlan::Deserialize(serialized_plan),
                     columns_.data(), string_pool_);
    return true;
  }

  void InsertUnchecked(const std::vector<InsertValue>& values) {
    for (uint32_t i = 0; i < values.size(); ++i) {
      impl::Column& col = columns_[i];
      switch (col.schema.nullability) {
        case ColumnSchema::kNonNull:
          break;
        case ColumnSchema::kSparseNull:
        case ColumnSchema::kDenseNull:
          BitVector* bv = col.overlay.GetNullBitVector();
          if (std::holds_alternative<nullptr_t>(values[i])) {
            bv->push_back(false);
            continue;
          }
          bv->push_back(true);
          break;
      }
      using S = impl::Storage;
      switch (col.schema.type) {
        case ColumnSchema::kDouble:
          col.storage.uget<S::Numeric<double>>().push_back(
              base::unchecked_get<double>(values[i]));
          break;
        case ColumnSchema::kInt64:
          col.storage.uget<S::Numeric<int64_t>>().push_back(
              base::unchecked_get<int64_t>(values[i]));
          break;
        case ColumnSchema::kInt32:
          col.storage.uget<S::Numeric<int32_t>>().push_back(
              base::unchecked_get<int32_t>(values[i]));
          break;
        case ColumnSchema::kUint32:
          col.storage.uget<S::Numeric<uint32_t>>().push_back(
              base::unchecked_get<uint32_t>(values[i]));
          break;
        case ColumnSchema::kId:
          ++col.storage.uget<S::Id>().size;
          break;
        case ColumnSchema::kString: {
          auto& storage = col.storage.uget<S::String>();
          StringPool::Id id = base::unchecked_get<StringPool::Id>(values[i]);
          if (id.is_null()) {
            // TODO: This is a hack.
            auto* bv = col.overlay.GetNullBitVector();
            PERFETTO_CHECK(bv);
            bv->clear(bv->size() - 1);
            continue;
          }
          storage.push_back(id);
          break;
        }
      }
    }
    row_count_++;
  }

 private:
  std::vector<impl::Column> columns_;
  uint32_t row_count_ = 0;
  const StringPool* string_pool_;
};

}  // namespace perfetto::trace_processor::dataframe

#endif  // SRC_TRACE_PROCESSOR_DATAFRAME_DATAFRAME_H_
