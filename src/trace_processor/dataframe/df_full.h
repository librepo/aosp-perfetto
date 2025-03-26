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

#ifndef SRC_TRACE_PROCESSOR_DATAFRAME_DF_FULL_H_
#define SRC_TRACE_PROCESSOR_DATAFRAME_DF_FULL_H_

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
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/public/compiler.h"
#include "src/trace_processor/containers/null_term_string_view.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/dataframe/containers.h"
#include "src/trace_processor/dataframe/memory.h"
#include "src/trace_processor/dataframe/type_set.h"
#include "src/trace_processor/util/glob.h"
#include "src/trace_processor/util/regex.h"

namespace perfetto::trace_processor::dataframe {
namespace types {

struct Identity {};
struct Uint32 {};
struct Int32 {};
struct Int64 {};
struct Double {};
struct String {};
using Content = TypeSet<Identity, Uint32, Int32, Int64, Double, String>;
using NumericContent = TypeSet<Uint32, Int32, Int64, Double>;
using NonStringContent = TypeSet<Identity, Uint32, Int32, Int64, Double>;

struct Eq {};
struct Ne {};
struct Lt {};
struct Le {};
struct Gt {};
struct Ge {};
struct IsNotNull {};
struct IsNull {};
struct Glob {};
struct Regex {};
using Op = TypeSet<Eq, Ne, Lt, Le, Gt, Ge, IsNotNull, IsNull, Glob, Regex>;
using RangeOp = TypeSet<Eq, Lt, Le, Gt, Ge>;
using LtLeGtGeOp = TypeSet<Lt, Le, Gt, Ge>;
using NullOp = TypeSet<IsNotNull, IsNull>;
using StringOp = TypeSet<Eq, Ne, Lt, Le, Gt, Ge, Glob, Regex>;
using OnlyStringOp = TypeSet<Glob, Regex>;
using NonStringOp = TypeSet<Eq, Ne, Lt, Le, Gt, Ge>;
using NonNullOp = TypeSet<Eq, Ne, Lt, Le, Gt, Ge, Glob, Regex>;

struct SparseNull {};
struct DenseNull {};
struct NonNull {};
using Nullability = TypeSet<NonNull, SparseNull, DenseNull>;

struct IdentitySorted {};
struct SetIdSorted {};
struct Sorted {};
struct Unsorted {};
using SortState = TypeSet<IdentitySorted, SetIdSorted, Sorted, Unsorted>;

struct Both {};
struct Begin {};
struct End {};
using BoundModifier = TypeSet<Both, Begin, End>;

struct EqualRange {};
struct LowerBound {};
struct UpperBound {};
using EqLbUb = TypeSet<EqualRange, LowerBound, UpperBound>;

}  // namespace types

struct FilterSpec {
  using Value = std::variant<nullptr_t, int64_t, double, const char*>;

  // Input parameters.
  uint32_t column_index;
  uint32_t original_index;
  types::Op op;

  // Output parameters.
  std::optional<uint32_t> value_index;
};

struct ColumnSpec {
  std::string name;
  types::Content content;
  types::SortState sort_state;
  types::Nullability nullability;
};

namespace insert_value {

struct Identity {};

}  // namespace insert_value

using InsertValue = std::variant<insert_value::Identity,
                                 uint32_t,
                                 int32_t,
                                 int64_t,
                                 double,
                                 StringPool::Id,
                                 nullptr_t>;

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
  struct Identity {
    uint32_t size;
  };
  Storage(Storage::Identity data) : data_(data) {}
  Storage(FlexVector<uint32_t> data) : data_(std::move(data)) {}
  Storage(FlexVector<int32_t> data) : data_(std::move(data)) {}
  Storage(FlexVector<int64_t> data) : data_(std::move(data)) {}
  Storage(FlexVector<double> data) : data_(std::move(data)) {}
  Storage(FlexVector<StringPool::Id> data) : data_(std::move(data)) {}

  template <typename T>
  auto& uget() {
    using U = types::Content::VariantTypeAtIndex<T, Variant>;
    return base::unchecked_get<U>(data_);
  }
  template <typename T>
  const auto& uget() const {
    using U = types::Content::VariantTypeAtIndex<T, Variant>;
    return base::unchecked_get<U>(data_);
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
  using Variant = std::variant<Identity,
                               FlexVector<uint32_t>,
                               FlexVector<int32_t>,
                               FlexVector<int64_t>,
                               FlexVector<double>,
                               FlexVector<StringPool::Id>>;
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

  Overlay(None n) : data_(n) {}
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

struct FilterValueHandle {
  uint32_t index;
};

struct CoercedResult {
  struct Identity {
    uint32_t value;
  };
  using Value =
      std::variant<Identity, uint32_t, int32_t, int64_t, double, const char*>;

  Value value;
  enum { kValid, kAllMatch, kNoneMatch } valid;
};

struct PrefixPopcount {
  uint32_t* operator*() { return value.data(); }
  const uint32_t* operator*() const { return value.data(); }
  Slab<uint32_t> value;
};

struct Range {
  uint32_t b;
  uint32_t e;
  size_t size() const { return e - b; }
};

namespace reg {
struct HandleBase {
  uint32_t index = std::numeric_limits<uint32_t>::max();
};

template <typename T>
struct RwHandle : HandleBase {
  static constexpr bool VerifyPreconditions() {
    static_assert(std::is_trivial_v<RwHandle<T>>);
    static_assert(sizeof(RwHandle<T>) == sizeof(uint32_t));
    return true;
  }
  static constexpr bool kPreconditions = VerifyPreconditions();
};

template <typename T>
struct ReadHandle : HandleBase {
  static constexpr bool VerifyPreconditions() {
    static_assert(std::is_trivial_v<ReadHandle<T>>);
    static_assert(sizeof(ReadHandle<T>) == sizeof(uint32_t));
    return true;
  }
  static constexpr bool kPreconditions = VerifyPreconditions();
  ReadHandle() = default;
  ReadHandle(RwHandle<T> index) : HandleBase{index.index} {}
};

template <typename T>
struct WriteHandle : HandleBase {
  static constexpr bool VerifyPreconditions() {
    static_assert(std::is_trivial_v<WriteHandle<T>>);
    static_assert(sizeof(WriteHandle<T>) == sizeof(uint32_t));
    return true;
  }
  static constexpr bool kPreconditions = VerifyPreconditions();
  WriteHandle() = default;
  WriteHandle(RwHandle<T> index) : HandleBase{index.index} {}
  explicit WriteHandle(uint32_t index) : HandleBase{index} {}
};

struct Empty {};

using Value =
    std::variant<Empty, PrefixPopcount, Range, Memory::Region, CoercedResult>;

}  // namespace reg

namespace bytecode {

struct Bytecode {
  uint32_t option;
  uint8_t args_buffer[28];

 protected:
  template <typename T>
  static constexpr auto MakeOffsetsArray() {
    constexpr auto kOffsets = MakeOffsetsArrayImpl<T>(
        std::make_index_sequence<std::tuple_size_v<T>>());
    static_assert(kOffsets[std::tuple_size_v<T>] <= sizeof(args_buffer));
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
static_assert(sizeof(Bytecode) <= 32);

template <typename TypeSet1>
struct TemplatedBytecode1 : Bytecode {
  using TS1 = TypeSet1;
  PERFETTO_ALWAYS_INLINE static constexpr uint32_t OpcodeOffset(const TS1& ts) {
    return ts.index();
  }
};

template <typename TypeSet1, typename TypeSet2>
struct TemplatedBytecode2 : Bytecode {
  using TS1 = TypeSet1;
  using TS2 = TypeSet2;
  PERFETTO_ALWAYS_INLINE static constexpr uint32_t OpcodeOffset(
      const TS1& ts1,
      const TS2& ts2) {
    return ts1.index() * TS2::kSize + ts2.index();
  }
};

inline base::StackString<32> ToString(uint32_t value) {
  return base::StackString<32>("%u", value);
}
inline base::StackString<64> ToString(const reg::HandleBase& value) {
  return base::StackString<64>("reg::HandleBase(%u)", value.index);
}
inline base::StackString<64> ToString(types::Op value) {
  return base::StackString<64>("types::Op(%d)", value.index());
}
inline base::StackString<64> ToString(Memory::StartOffset value) {
  return base::StackString<64>("Memory::StartOffset(%u)", value.value);
}
inline base::StackString<64> ToString(Memory::EndOffset value) {
  return base::StackString<64>("Memory::EndOffset(%u)", value.value);
}
inline base::StackString<64> ToString(FilterValueHandle value) {
  return base::StackString<64>("FilterValueHandle(%u)", value.index);
}
inline base::StackString<64> ToString(types::BoundModifier bound) {
  return base::StackString<64>("types::BoundModifier(%d)", bound.index());
}
inline base::StackString<64> ToString(types::StringOp value) {
  return base::StackString<64>("types::StringOp(%d)", value.index());
}

#define PERFETTO_DATAFRAME_BYTECODE_IMPL_5(t1, n1, t2, n2, t3, n3, t4, n4, t5, \
                                           n5)                                 \
  enum Field : size_t {                                                        \
    n1 = 0,                                                                    \
    n2,                                                                        \
    n3,                                                                        \
    n4,                                                                        \
    n5,                                                                        \
  };                                                                           \
  using tuple = std::tuple<t1, t2, t3, t4, t5>;                                \
                                                                               \
  static constexpr auto kOffsets = MakeOffsetsArray<tuple>();                  \
                                                                               \
  template <Field N>                                                           \
  const auto& arg() const {                                                    \
    return *reinterpret_cast<const std::tuple_element_t<N, tuple>*>(           \
        args_buffer + kOffsets[N]);                                            \
  }                                                                            \
  template <Field N>                                                           \
  auto& arg() {                                                                \
    return *reinterpret_cast<std::tuple_element_t<N, tuple>*>(args_buffer +    \
                                                              kOffsets[N]);    \
  }                                                                            \
  std::string ToString() const {                                               \
    return base::StackString<256>("[%s=%s, %s=%s, %s=%s, %s=%s, %s=%s]", #n1,  \
                                  bytecode::ToString(arg<n1>()).c_str(), #n2,  \
                                  bytecode::ToString(arg<n2>()).c_str(), #n3,  \
                                  bytecode::ToString(arg<n3>()).c_str(), #n4,  \
                                  bytecode::ToString(arg<n4>()).c_str(), #n5,  \
                                  bytecode::ToString(arg<n5>()).c_str())       \
        .ToStdString();                                                        \
  }                                                                            \
  static void UnusedForWarningSuppresssion()

#define PERFETTO_DATAFRAME_BYTECODE_IMPL_4(t1, n1, t2, n2, t3, n3, t4, n4)     \
  PERFETTO_DATAFRAME_BYTECODE_IMPL_5(t1, n1, t2, n2, t3, n3, t4, n4, uint32_t, \
                                     pad5)

#define PERFETTO_DATAFRAME_BYTECODE_IMPL_3(t1, n1, t2, n2, t3, n3) \
  PERFETTO_DATAFRAME_BYTECODE_IMPL_4(t1, n1, t2, n2, t3, n3, uint32_t, pad4)

#define PERFETTO_DATAFRAME_BYTECODE_IMPL_2(t1, n1, t2, n2) \
  PERFETTO_DATAFRAME_BYTECODE_IMPL_3(t1, n1, t2, n2, uint32_t, pad3)

#define PERFETTO_DATAFRAME_BYTECODE_IMPL_1(t1, n1) \
  PERFETTO_DATAFRAME_BYTECODE_IMPL_2(t1, n1, uint32_t, pad2)

struct InitRange : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_2(uint32_t,
                                     size,
                                     reg::WriteHandle<Range>,
                                     dest_register);
};
struct RegionFromOffsets : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_3(Memory::StartOffset,
                                     start,
                                     Memory::EndOffset,
                                     end,
                                     reg::WriteHandle<Memory::Region>,
                                     dest_register);
};
struct Iota : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_2(reg::ReadHandle<Range>,
                                     source_register,
                                     reg::RwHandle<Memory::Region>,
                                     update_register);
};
struct CoerceValueBase : TemplatedBytecode1<types::Content> {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_3(FilterValueHandle,
                                     fval_handle,
                                     reg::WriteHandle<CoercedResult>,
                                     write_register,
                                     types::NonNullOp,
                                     op);
};
template <typename T>
struct CoerceValue : CoerceValueBase {
  static_assert(TS1::Contains<T>());
};
struct Uint32SetIdSortedEq : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_3(uint32_t,
                                     col,
                                     reg::ReadHandle<CoercedResult>,
                                     val_register,
                                     reg::RwHandle<Range>,
                                     update_register);
};
struct SortedFilterBase : TemplatedBytecode2<types::Content, types::EqLbUb> {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_4(uint32_t,
                                     col,
                                     reg::ReadHandle<CoercedResult>,
                                     val_register,
                                     reg::RwHandle<Range>,
                                     update_register,
                                     types::BoundModifier,
                                     write_result_to);
};
template <typename T, typename RangeOp>
struct SortedFilter : SortedFilterBase {
  static_assert(TS1::Contains<T>());
  static_assert(TS2::Contains<RangeOp>());
};
struct NonStringFilterBase
    : TemplatedBytecode2<types::NonStringContent, types::NonStringOp> {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_4(uint32_t,
                                     col,
                                     reg::ReadHandle<CoercedResult>,
                                     val_register,
                                     reg::ReadHandle<Memory::Region>,
                                     source_register,
                                     reg::RwHandle<Memory::Region>,
                                     update_register);
};
template <typename T, typename NonStringOp>
struct NonStringFilter : NonStringFilterBase {
  static_assert(TS1::Contains<T>());
  static_assert(TS2::Contains<NonStringOp>());
};
struct StringFilterBase : TemplatedBytecode1<types::StringOp> {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_4(uint32_t,
                                     col,
                                     reg::ReadHandle<CoercedResult>,
                                     val_register,
                                     reg::ReadHandle<Memory::Region>,
                                     source_register,
                                     reg::RwHandle<Memory::Region>,
                                     update_register);
};
template <typename StringOp>
struct StringFilter : StringFilterBase {};
struct PrefixPopcount : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_2(uint32_t,
                                     col,
                                     reg::WriteHandle<impl::PrefixPopcount>,
                                     dest_register);
};
struct SparseNull : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_4(uint32_t,
                                     col,
                                     reg::ReadHandle<impl::PrefixPopcount>,
                                     popcount_register,
                                     reg::ReadHandle<Memory::Region>,
                                     source_register,
                                     reg::WriteHandle<Memory::Region>,
                                     dest_register);
};
struct NullFilterBase : TemplatedBytecode1<types::NullOp> {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_2(uint32_t,
                                     col,
                                     reg::RwHandle<Memory::Region>,
                                     update_register);
};
template <typename NullOp>
struct NullFilter : NullFilterBase {};
struct StrideExpandedCopy : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_3(reg::ReadHandle<Memory::Region>,
                                     source_register,
                                     reg::RwHandle<Memory::Region>,
                                     update_register,
                                     uint32_t,
                                     stride);
};
struct StrideSparseNull : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_5(uint32_t,
                                     col,
                                     reg::ReadHandle<impl::PrefixPopcount>,
                                     popcount_register,
                                     reg::ReadHandle<Memory::Region>,
                                     read_register,
                                     uint32_t,
                                     offset,
                                     uint32_t,
                                     stride);
};
struct StrideDenseNull : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_4(uint32_t,
                                     col,
                                     reg::ReadHandle<Memory::Region>,
                                     read_register,
                                     uint32_t,
                                     offset,
                                     uint32_t,
                                     stride);
};
struct ClearRegister : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_1(reg::WriteHandle<reg::Empty>,
                                     dest_register);
};
struct SetRegionSizeToZero : Bytecode {
  PERFETTO_DATAFRAME_BYTECODE_IMPL_1(reg::RwHandle<Memory::Region>,
                                     update_register);
};

#define PERFETTO_DATAFRAME_BYTECODE_LIST(X)           \
  X(InitRange)                                        \
  X(RegionFromOffsets)                                \
  X(Iota)                                             \
  X(CoerceValue<types::Identity>)                     \
  X(CoerceValue<types::Uint32>)                       \
  X(CoerceValue<types::Int32>)                        \
  X(CoerceValue<types::Int64>)                        \
  X(CoerceValue<types::Double>)                       \
  X(CoerceValue<types::String>)                       \
  X(SortedFilter<types::Identity, types::EqualRange>) \
  X(SortedFilter<types::Identity, types::LowerBound>) \
  X(SortedFilter<types::Identity, types::UpperBound>) \
  X(SortedFilter<types::Uint32, types::EqualRange>)   \
  X(SortedFilter<types::Uint32, types::LowerBound>)   \
  X(SortedFilter<types::Uint32, types::UpperBound>)   \
  X(SortedFilter<types::Int32, types::EqualRange>)    \
  X(SortedFilter<types::Int32, types::LowerBound>)    \
  X(SortedFilter<types::Int32, types::UpperBound>)    \
  X(SortedFilter<types::Int64, types::EqualRange>)    \
  X(SortedFilter<types::Int64, types::LowerBound>)    \
  X(SortedFilter<types::Int64, types::UpperBound>)    \
  X(SortedFilter<types::Double, types::EqualRange>)   \
  X(SortedFilter<types::Double, types::LowerBound>)   \
  X(SortedFilter<types::Double, types::UpperBound>)   \
  X(SortedFilter<types::String, types::EqualRange>)   \
  X(SortedFilter<types::String, types::LowerBound>)   \
  X(SortedFilter<types::String, types::UpperBound>)   \
  X(Uint32SetIdSortedEq)                              \
  X(NonStringFilter<types::Identity, types::Eq>)      \
  X(NonStringFilter<types::Identity, types::Ne>)      \
  X(NonStringFilter<types::Identity, types::Lt>)      \
  X(NonStringFilter<types::Identity, types::Le>)      \
  X(NonStringFilter<types::Identity, types::Gt>)      \
  X(NonStringFilter<types::Identity, types::Ge>)      \
  X(NonStringFilter<types::Uint32, types::Eq>)        \
  X(NonStringFilter<types::Uint32, types::Ne>)        \
  X(NonStringFilter<types::Uint32, types::Lt>)        \
  X(NonStringFilter<types::Uint32, types::Le>)        \
  X(NonStringFilter<types::Uint32, types::Gt>)        \
  X(NonStringFilter<types::Uint32, types::Ge>)        \
  X(NonStringFilter<types::Int32, types::Eq>)         \
  X(NonStringFilter<types::Int32, types::Ne>)         \
  X(NonStringFilter<types::Int32, types::Lt>)         \
  X(NonStringFilter<types::Int32, types::Le>)         \
  X(NonStringFilter<types::Int32, types::Gt>)         \
  X(NonStringFilter<types::Int32, types::Ge>)         \
  X(NonStringFilter<types::Int64, types::Eq>)         \
  X(NonStringFilter<types::Int64, types::Ne>)         \
  X(NonStringFilter<types::Int64, types::Lt>)         \
  X(NonStringFilter<types::Int64, types::Le>)         \
  X(NonStringFilter<types::Int64, types::Gt>)         \
  X(NonStringFilter<types::Int64, types::Ge>)         \
  X(NonStringFilter<types::Double, types::Eq>)        \
  X(NonStringFilter<types::Double, types::Ne>)        \
  X(NonStringFilter<types::Double, types::Lt>)        \
  X(NonStringFilter<types::Double, types::Le>)        \
  X(NonStringFilter<types::Double, types::Gt>)        \
  X(NonStringFilter<types::Double, types::Ge>)        \
  X(StringFilter<types::Eq>)                          \
  X(StringFilter<types::Ne>)                          \
  X(StringFilter<types::Lt>)                          \
  X(StringFilter<types::Le>)                          \
  X(StringFilter<types::Gt>)                          \
  X(StringFilter<types::Ge>)                          \
  X(StringFilter<types::Glob>)                        \
  X(StringFilter<types::Regex>)                       \
  X(NullFilter<types::IsNull>)                        \
  X(NullFilter<types::IsNotNull>)                     \
  X(PrefixPopcount)                                   \
  X(SparseNull)                                       \
  X(StrideExpandedCopy)                               \
  X(StrideSparseNull)                                 \
  X(StrideDenseNull)                                  \
  X(ClearRegister)                                    \
  X(SetRegionSizeToZero)

#define PERFETTO_DATAFRAME_BYTECODE_VARIANT(...) __VA_ARGS__,

using BytecodeVariant = std::variant<PERFETTO_DATAFRAME_BYTECODE_LIST(
    PERFETTO_DATAFRAME_BYTECODE_VARIANT) std::monostate>;

using BytecodeVector = base::SmallVector<Bytecode, 16>;

inline std::string ToString(Bytecode op) {
#define PERFETTO_DATAFRAME_BYTECODE_CASE_TO_STRING(...) \
  case base::variant_index<bytecode::BytecodeVariant,   \
                           bytecode::__VA_ARGS__>():    \
    return bytecode::__VA_ARGS__{op}.ToString();
  switch (op.option) {
    PERFETTO_DATAFRAME_BYTECODE_LIST(PERFETTO_DATAFRAME_BYTECODE_CASE_TO_STRING)
    default:
      PERFETTO_FATAL("Unknown opcode %u", op.option);
  }
}

template <typename T>
constexpr uint32_t Index() {
  return base::variant_index<BytecodeVariant, T>();
}

template <template <typename> typename T, typename V1>
PERFETTO_ALWAYS_INLINE constexpr uint32_t Index(const V1& f) {
  using Start = T<typename V1::template GetTypeAtIndex<0>>;
  using End = T<typename V1::template GetTypeAtIndex<V1::kSize - 1>>;
  uint32_t offset = Start::OpcodeOffset(f);
  PERFETTO_DCHECK(offset < Index<End>() - Index<Start>());
  return Index<Start>() + offset;
}

template <template <typename, typename> typename T, typename V1, typename V2>
PERFETTO_ALWAYS_INLINE constexpr uint32_t Index(const V1& f, const V2& s) {
  using Start = T<typename V1::template GetTypeAtIndex<0>,
                  typename V2::template GetTypeAtIndex<0>>;
  using End = T<typename V1::template GetTypeAtIndex<V1::kSize - 1>,
                typename V2::template GetTypeAtIndex<V2::kSize - 1>>;
  uint32_t offset = Start::OpcodeOffset(f, s);
  PERFETTO_DCHECK(offset < Index<End>() - Index<Start>());
  return Index<Start>() + offset;
}

}  // namespace bytecode

namespace comparators {

template <typename T>
struct StringComparator {
  bool operator()(StringPool::Id lhs, NullTermStringView rhs) const {
    if constexpr (std::is_same_v<T, types::Lt>) {
      return pool_->Get(lhs) < rhs;
    } else if constexpr (std::is_same_v<T, types::Le>) {
      return pool_->Get(lhs) <= rhs;
    } else if constexpr (std::is_same_v<T, types::Gt>) {
      return pool_->Get(lhs) > rhs;
    } else if constexpr (std::is_same_v<T, types::Ge>) {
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
template <typename T, typename Op>
auto NumericComparator() {
  if constexpr (std::is_same_v<Op, types::Eq>) {
    return std::equal_to<T>();
  } else if constexpr (std::is_same_v<Op, types::Ne>) {
    return std::not_equal_to<T>();
  } else if constexpr (std::is_same_v<Op, types::Lt>) {
    return std::less<T>();
  } else if constexpr (std::is_same_v<Op, types::Le>) {
    return std::less_equal<T>();
  } else if constexpr (std::is_same_v<Op, types::Gt>) {
    return std::greater<T>();
  } else if constexpr (std::is_same_v<Op, types::Ge>) {
    return std::greater_equal<T>();
  } else {
    static_assert(false);
  }
}

}  // namespace comparators

struct QueryPlan {
  struct Init {
    uint32_t filter_value_count = 0;
    reg::ReadHandle<Memory::Region> output_register{};
    std::array<uint32_t, 16> col_to_output_offset;
    uint32_t output_per_row = 0;
    Memory::InitArgs memory_init;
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
  ColumnSpec spec;
  Storage storage;
  Overlay overlay;
};

template <typename T>
PERFETTO_ALWAYS_INLINE bool HandleInvalidCoercedValue(
    const CoercedResult& value,
    T& update) {
  static_assert(std::is_same_v<T, Range> || std::is_same_v<T, Memory::Region>);
  if (PERFETTO_UNLIKELY(value.valid != CoercedResult::kValid)) {
    if (value.valid == CoercedResult::kNoneMatch) {
      update.e = update.b;
    }
    return false;
  }
  return true;
}

class Interpreter {
 public:
  Interpreter(bytecode::BytecodeVector bytecode,
              Memory::InitArgs init_args,
              uint32_t filter_value_count,
              const Column* columns,
              const StringPool* spool)
      : bytecode_(std::move(bytecode)),
        memory_(init_args),
        filter_value_count_(filter_value_count),
        columns_(columns),
        spool_(spool) {}

  // Not movable because it's a very large object and the move cost would be
  // high. Phandleer constructing in place.
  Interpreter(Interpreter&&) = delete;
  Interpreter& operator=(Interpreter&&) = delete;

#define PERFETTO_DATAFRAME_BYTECODE_CASE_FN(...)      \
  case base::variant_index<bytecode::BytecodeVariant, \
                           bytecode::__VA_ARGS__>():  \
    __VA_ARGS__(bytecode::__VA_ARGS__{bytecode});     \
    break;

  const Memory::Region& Execute(
      reg::ReadHandle<Memory::Region> output_register) {
    for (const auto& bytecode : bytecode_) {
      switch (bytecode.option) {
        PERFETTO_DATAFRAME_BYTECODE_LIST(PERFETTO_DATAFRAME_BYTECODE_CASE_FN)
        default:
          PERFETTO_ASSUME(false);
      }
    }
    return Reg(output_register);
  }

  std::pair<FilterSpec::Value*, FilterSpec::Value*> GetFilterValues() {
    return {filter_values_.data(), filter_values_.data() + filter_value_count_};
  }

  const Column* columns() const { return columns_; }

 private:
  PERFETTO_ALWAYS_INLINE void InitRange(const bytecode::InitRange& init) {
    using B = bytecode::InitRange;
    WriteReg(init.arg<B::dest_register>(), Range{0, init.arg<B::size>()});
  }

  PERFETTO_ALWAYS_INLINE void RegionFromOffsets(
      const bytecode::RegionFromOffsets& r) {
    using B = bytecode::RegionFromOffsets;
    WriteReg(r.arg<B::dest_register>(),
             memory_.ToRegion(r.arg<B::start>(), r.arg<B::end>()));
  }

  PERFETTO_ALWAYS_INLINE void Iota(const bytecode::Iota& r) {
    using B = bytecode::Iota;
    const auto& source = Reg(r.arg<B::source_register>());

    auto update = Reg(r.arg<B::update_register>());
    PERFETTO_DCHECK(source.size() <= update.size());
    update.e = update.b + source.size();
    std::iota(update.b, update.e, source.b);
  }

  PERFETTO_ALWAYS_INLINE void ClearRegister(
      const bytecode::ClearRegister& clear) {
    using B = bytecode::ClearRegister;
    WriteReg(clear.arg<B::dest_register>(), reg::Empty{});
  }

  template <typename T>
  PERFETTO_ALWAYS_INLINE void CoerceValue(const bytecode::CoerceValueBase& f) {
    using B = bytecode::CoerceValueBase;
    auto& value = filter_values_[f.arg<B::fval_handle>().index];

    using M = std::variant_alternative_t<types::Content::GetTypeIndex<T>(),
                                         CoercedResult::Value>;
    ConversionResult convres;
    M out;
    if constexpr (types::NumericContent::Contains<T>()) {
      convres = NumericValueConvert(value, f.arg<B::op>(), out);
    } else if constexpr (std::is_same_v<T, types::Identity>) {
      uint32_t val;
      convres = NumericValueConvert(value, f.arg<B::op>(), val);
      out = CoercedResult::Identity{val};
    } else if constexpr (std::is_same_v<T, types::String>) {
      convres = StringValueConvert(value, f.arg<B::op>(), out);
    } else {
      static_assert(false, "Unsupported type");
    }
    CoercedResult result;
    switch (convres) {
      case ConversionResult::kContinue:
        result.valid = CoercedResult::kValid;
        result.value = out;
        break;
      case ConversionResult::kEmpty:
        result.valid = CoercedResult::kNoneMatch;
        break;
      case ConversionResult::kNoChange:
        result.valid = CoercedResult::kAllMatch;
        break;
    }
    WriteReg(f.arg<B::write_register>(), result);
  }

  template <typename T, typename RangeOp>
  PERFETTO_ALWAYS_INLINE void SortedFilter(
      const bytecode::SortedFilterBase& f) {
    using B = bytecode::SortedFilterBase;

    const CoercedResult& value = Reg(f.arg<B::val_register>());
    auto& update = Reg(f.arg<B::update_register>());
    if (!HandleInvalidCoercedValue(value, update)) {
      return;
    }
    using M = types::Content::VariantTypeAtIndex<T, CoercedResult::Value>;
    M val = base::unchecked_get<M>(value.value);
    if constexpr (std::is_same_v<T, types::Identity>) {
      uint32_t inner_val = val.value;
      if constexpr (std::is_same_v<RangeOp, types::EqualRange>) {
        bool in_bounds = inner_val >= update.b && inner_val < update.e;
        update.b = inner_val;
        update.e = inner_val + in_bounds;
      } else {
        if (inner_val >= update.b && inner_val < update.e) {
          types::BoundModifier bound = f.arg<B::write_result_to>();
          auto& res = bound.Is<types::Begin>() ? update.b : update.e;
          res = inner_val + std::is_same_v<RangeOp, types::UpperBound>;
        } else {
          update.e = update.b;
        }
      }
    } else if constexpr (types::NumericContent::Contains<T>() ||
                         std::is_same_v<T, types::String>) {
      const auto& storage = columns_[f.arg<B::col>()].storage.uget<T>();
      auto lb_comparator = [&]() {
        if constexpr (std::is_same_v<T, types::String>) {
          return comparators::StringComparator<types::Lt>{spool_};
        } else {
          return std::less<void>();
        }
      };
      auto ub_comparator = [&]() {
        if constexpr (std::is_same_v<T, types::String>) {
          return comparators::StringLessInvert{spool_};
        } else {
          return std::greater<void>();
        }
      };
      if constexpr (std::is_same_v<RangeOp, types::EqualRange>) {
        auto it =
            std::lower_bound(storage.begin() + update.b,
                             storage.begin() + update.e, val, lb_comparator());
        auto eq_value = [&]() {
          if constexpr (std::is_same_v<T, types::String>) {
            return spool_->GetId(base::StringView(val))
                .value_or(StringPool::Id::Null());
          } else {
            return val;
          }
        };
        const auto eq_val = eq_value();
        for (; it != storage.end(); ++it) {
          if (*it != eq_val) {
            break;
          }
        }
        update.e = it - storage.begin();
      } else if constexpr (std::is_same_v<RangeOp, types::LowerBound>) {
        auto it =
            std::lower_bound(storage.begin() + update.b,
                             storage.begin() + update.e, val, lb_comparator());
        update.e = it - storage.begin();
      } else if constexpr (std::is_same_v<RangeOp, types::UpperBound>) {
        auto it =
            std::upper_bound(storage.begin() + update.b,
                             storage.begin() + update.e, val, ub_comparator());
        update.e = it - storage.begin();
      }
    } else {
      static_assert(false, "Unsupported type");
    }
  }

  PERFETTO_ALWAYS_INLINE void Uint32SetIdSortedEq(
      const bytecode::Uint32SetIdSortedEq& f) {
    using B = bytecode::Uint32SetIdSortedEq;

    const CoercedResult& value = Reg(f.arg<B::val_register>());
    auto& update = Reg(f.arg<B::update_register>());
    if (!HandleInvalidCoercedValue(value, update)) {
      return;
    }
    using M =
        types::Content::VariantTypeAtIndex<types::Uint32, CoercedResult::Value>;
    M val = base::unchecked_get<M>(value.value);
    const auto& storage =
        columns_[f.arg<B::col>()].storage.uget<types::Uint32>();
    const auto* start =
        std::clamp(storage.begin() + val, storage.begin() + update.b,
                   storage.begin() + update.e);
    const auto* it = start;
    for (; it != storage.begin() + update.e; ++it) {
      if (*it != val) {
        break;
      }
    }
    update.e = it - storage.begin();
  }

  template <typename T, typename Op>
  PERFETTO_ALWAYS_INLINE void NonStringFilter(
      const bytecode::NonStringFilterBase& nf) {
    using B = bytecode::NonStringFilter<T, Op>;
    const CoercedResult& value = Reg(nf.arg<B::val_register>());
    auto& update = Reg(nf.arg<B::update_register>());
    if (!HandleInvalidCoercedValue(value, update)) {
      return;
    }
    const auto& source = Reg(nf.arg<B::source_register>());
    const Storage& storage = columns_[nf.arg<B::col>()].storage;
    using M = types::Content::VariantTypeAtIndex<T, CoercedResult::Value>;
    if constexpr (std::is_same_v<T, types::Identity>) {
      update.e = IdentityFilter(source, update.b,
                                base::unchecked_get<M>(value.value).value,
                                comparators::NumericComparator<uint32_t, Op>());
    } else {
      update.e = Filter(storage.udata<T>(), source, update.b,
                        base::unchecked_get<M>(value.value),
                        comparators::NumericComparator<M, Op>());
    }
  }

  template <typename Op>
  PERFETTO_ALWAYS_INLINE void StringFilter(
      const bytecode::StringFilterBase& tr) {
    using B = bytecode::StringFilterBase;
    const CoercedResult& value = Reg(tr.arg<B::val_register>());
    auto& update = Reg(tr.arg<B::update_register>());
    if (!HandleInvalidCoercedValue(value, update)) {
      return;
    }
    const char* val = base::unchecked_get<const char*>(value.value);
    const auto& source = Reg(tr.arg<B::source_register>());
    const StringPool::Id* ptr =
        columns_[tr.arg<B::col>()].storage.udata<types::String>();
    update.e = FilterStringOp<Op>(ptr, source, update.b, val);
  }

  template <typename T>
  PERFETTO_ALWAYS_INLINE void NullFilter(
      const bytecode::NullFilterBase& filter) {
    using B = bytecode::NullFilterBase;
    const auto& overlay = columns_[filter.arg<B::col>()].overlay;
    auto& update = Reg(filter.arg<B::update_register>());
    if constexpr (std::is_same_v<T, types::IsNotNull>) {
      update.e = overlay.GetNullBitVector()->template PackLeft<false>(
          update.b, update.e, update.b);
    } else {
      update.e = overlay.GetNullBitVector()->template PackLeft<true>(
          update.b, update.e, update.b);
    }
  }

  PERFETTO_ALWAYS_INLINE void PrefixPopcount(
      const bytecode::PrefixPopcount& popcount) {
    using B = bytecode::PrefixPopcount;
    if (MaybeReg<impl::PrefixPopcount>(popcount.arg<B::dest_register>())) {
      return;
    }
    const auto& overlay = columns_[popcount.arg<B::col>()].overlay;
    WriteReg(
        popcount.arg<B::dest_register>(),
        impl::PrefixPopcount{overlay.GetNullBitVector()->PrefixPopcount()});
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
        *Reg<impl::PrefixPopcount>(tr.arg<B::popcount_register>());
    for (uint32_t* it = source.b; it != source.e; ++it) {
      uint32_t s = *it;
      *out++ =
          static_cast<uint32_t>(popcnt[s / 64] + bv.set_bits_until_in_word(s));
    }
    WriteReg(tr.arg<B::dest_register>(), Memory::Region{dest_begin, out});
  }

  PERFETTO_ALWAYS_INLINE void StrideExpandedCopy(
      const bytecode::StrideExpandedCopy& tr) {
    using B = bytecode::StrideExpandedCopy;
    const auto& source = Reg(tr.arg<B::source_register>());
    auto& update = Reg(tr.arg<B::update_register>());
    uint32_t stride = tr.arg<B::stride>();
    PERFETTO_DCHECK(source.size() * stride <= update.size());
    update.e = update.b + source.size() * stride;
    uint32_t* ptr = update.e - stride;
    for (uint32_t* it = source.e; it >= source.b; --it) {
      *ptr = *it;
      ptr -= stride;
    }
  }

  PERFETTO_ALWAYS_INLINE void StrideSparseNull(
      const bytecode::StrideSparseNull& tr) {
    using B = bytecode::StrideSparseNull;
    const BitVector& bv =
        *columns_[tr.arg<B::col>()].overlay.GetNullBitVector();
    Memory::Region source = Reg(tr.arg<B::read_register>());
    uint32_t stride = tr.arg<B::stride>();
    uint32_t offset = tr.arg<B::offset>();
    const uint32_t* popcnt =
        *Reg<impl::PrefixPopcount>(tr.arg<B::popcount_register>());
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
    Memory::Region source = Reg(tr.arg<B::read_register>());
    uint32_t stride = tr.arg<B::stride>();
    uint32_t offset = tr.arg<B::offset>();
    for (uint32_t* it = source.b; it < source.e; it += stride) {
      it[offset] = bv.is_set(*it) ? *it : std::numeric_limits<uint32_t>::max();
    }
  }

  PERFETTO_ALWAYS_INLINE void SetRegionSizeToZero(
      const bytecode::SetRegionSizeToZero& tr) {
    using B = bytecode::SetRegionSizeToZero;
    Memory::Region& indices = Reg(tr.arg<B::update_register>());
    indices.e = indices.b;
  }

  template <typename Op>
  PERFETTO_ALWAYS_INLINE uint32_t* FilterStringOp(const StringPool::Id* data,
                                                  const Memory::Region& input,
                                                  uint32_t* output,
                                                  const char* val) {
    if constexpr (std::is_same_v<Op, types::Eq>) {
      return StringFilterEq(data, input, output, val);
    } else if constexpr (std::is_same_v<Op, types::Ne>) {
      return StringFilterNe(data, input, output, val);
    } else if constexpr (std::is_same_v<Op, types::Glob>) {
      return StringFilterGlob(data, input, output, val);
    } else if constexpr (std::is_same_v<Op, types::Regex>) {
      return StringFilterRegex(data, input, output, val);
    } else {
      return Filter(data, input, output, NullTermStringView(val),
                    comparators::StringComparator<Op>{spool_});
    }
  }

  template <typename Comparator, typename V, typename I>
  [[nodiscard]] PERFETTO_ALWAYS_INLINE static uint32_t* Filter(
      const I* data,
      const Memory::Region& input,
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
  [[nodiscard]] PERFETTO_ALWAYS_INLINE static uint32_t* IdentityFilter(
      const Memory::Region& input,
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

  PERFETTO_ALWAYS_INLINE uint32_t* StringFilterEq(const StringPool::Id* data,
                                                  const Memory::Region& input,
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
                                                  const Memory::Region& input,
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
                                                    const Memory::Region& input,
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

  PERFETTO_ALWAYS_INLINE uint32_t* StringFilterRegex(
      const StringPool::Id* data,
      const Memory::Region& input,
      uint32_t* output,
      const char* val) {
    auto regex = regex::Regex::Create(val);
    if (!regex.ok()) {
      return output;
    }
    return Filter(data, input, output, regex.value(),
                  comparators::Regex{spool_});
  }

  enum class ConversionResult {
    kEmpty,
    kNoChange,
    kContinue,
  };

  template <typename T>
  [[nodiscard]] PERFETTO_ALWAYS_INLINE static ConversionResult
  NumericValueConvert(const FilterSpec::Value& value,
                      types::NonNullOp op,
                      T& out) {
    if constexpr (std::is_same_v<T, double>) {
      return DoubleValueConvert(value, op, out);
    } else if constexpr (std::is_integral_v<T>) {
      return IntegerValueConvert<T>(value, op, out);
    } else if constexpr (std::is_same_v<T, uint32_t>) {
    } else {
      static_assert(false);
    }
  }

  template <typename T>
  [[nodiscard]] PERFETTO_ALWAYS_INLINE static ConversionResult
  IntegerValueConvert(const FilterSpec::Value& value,
                      types::NonNullOp op,
                      T& out) {
    using Op = types::NonNullOp;
    static_assert(std::is_integral_v<T>);
    if (PERFETTO_LIKELY(std::holds_alternative<int64_t>(value))) {
      int64_t res = base::unchecked_get<int64_t>(value);
      bool is_small = res < std::numeric_limits<T>::min();
      bool is_big = res > std::numeric_limits<T>::max();
      if (PERFETTO_UNLIKELY(is_small || is_big)) {
        switch (op.index()) {
          case Op::GetTypeIndex<types::Lt>():
          case Op::GetTypeIndex<types::Le>():
            if (is_small) {
              return ConversionResult::kEmpty;
            }
            break;
          case Op::GetTypeIndex<types::Gt>():
          case Op::GetTypeIndex<types::Ge>():
            if (is_big) {
              return ConversionResult::kEmpty;
            }
            break;
          case Op::GetTypeIndex<types::Eq>():
            return ConversionResult::kEmpty;
          case Op::GetTypeIndex<types::Ne>():
            // Do nothing.
            break;
          default:
            PERFETTO_FATAL("Invalid numeric filter op");
        }
        return ConversionResult::kNoChange;
      }
      out = static_cast<T>(res);
      return ConversionResult::kContinue;
    }
    if (PERFETTO_LIKELY(std::holds_alternative<double>(value))) {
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
        return ConversionResult::kEmpty;
      }

      bool is_small = d < kMin;
      bool is_big = d > kMax;
      if (PERFETTO_LIKELY(d == trunc(d) && !is_small && !is_big)) {
        out = static_cast<T>(d);
        return ConversionResult::kContinue;
      }

      switch (op.index()) {
        case types::NonStringOp::GetTypeIndex<types::Lt>():
          return DoubleToInt<T, std::ceil>(is_small, is_big, d, out);
        case types::NonStringOp::GetTypeIndex<types::Le>():
          return DoubleToInt<T, std::floor>(is_small, is_big, d, out);
        case types::NonStringOp::GetTypeIndex<types::Gt>():
          return DoubleToInt<T, std::ceil>(is_big, is_small, d, out);
        case types::NonStringOp::GetTypeIndex<types::Ge>():
          return DoubleToInt<T, std::floor>(is_big, is_small, d, out);
        case types::NonStringOp::GetTypeIndex<types::Eq>():
          return ConversionResult::kEmpty;
        case types::NonStringOp::GetTypeIndex<types::Ne>():
          // Do nothing.
          return ConversionResult::kNoChange;
        default:
          PERFETTO_FATAL("Invalid numeric filter op");
      }
    }
    return NumericConvertNonNumericValue(value, op);
  }

  [[nodiscard]] PERFETTO_ALWAYS_INLINE static ConversionResult
  DoubleValueConvert(const FilterSpec::Value& value,
                     types::NonNullOp op,
                     double& out) {
    using Op = types::NonStringOp;
    if (PERFETTO_LIKELY(std::holds_alternative<double>(value))) {
      out = base::unchecked_get<double>(value);
      return ConversionResult::kContinue;
    }
    if (PERFETTO_LIKELY(std::holds_alternative<int64_t>(value))) {
      int64_t i = base::unchecked_get<int64_t>(value);
      auto iad = static_cast<double>(i);
      int64_t iad_int = static_cast<int64_t>(iad);
      if (i == iad_int) {
        out = iad;
        return ConversionResult::kContinue;
      }
      switch (op.index()) {
        case Op::GetTypeIndex<types::Lt>():
          out = iad_int > i ? iad
                            : std::nextafter(
                                  iad, std::numeric_limits<double>::infinity());
          return ConversionResult::kContinue;
        case Op::GetTypeIndex<types::Le>():
          out = iad_int < i
                    ? iad
                    : std::nextafter(iad,
                                     -std::numeric_limits<double>::infinity());
          return ConversionResult::kContinue;
        case Op::GetTypeIndex<types::Gt>():
          out = iad_int > i ? iad
                            : std::nextafter(
                                  iad, std::numeric_limits<double>::infinity());
          return ConversionResult::kContinue;
        case Op::GetTypeIndex<types::Ge>():
          out = iad_int < i
                    ? iad
                    : std::nextafter(iad,
                                     -std::numeric_limits<double>::infinity());
          return ConversionResult::kContinue;
        case Op::GetTypeIndex<types::Eq>():
          return ConversionResult::kEmpty;
        case Op::GetTypeIndex<types::Ne>():
          // Do nothing.
          return ConversionResult::kNoChange;
        default:
          PERFETTO_FATAL("Invalid numeric filter op");
      }
    }
    return NumericConvertNonNumericValue(value, op);
  }

  template <typename T, double (*fn)(double)>
  PERFETTO_ALWAYS_INLINE static ConversionResult DoubleToInt(bool no_data,
                                                             bool all_data,
                                                             double d,
                                                             T& out) {
    if (no_data) {
      return ConversionResult::kEmpty;
    }
    if (all_data) {
      return ConversionResult::kNoChange;
    }
    out = static_cast<T>(fn(d));
    return ConversionResult::kContinue;
  }

  PERFETTO_ALWAYS_INLINE static ConversionResult NumericConvertNonNumericValue(
      const FilterSpec::Value& value,
      types::NonNullOp op) {
    if (std::holds_alternative<const char*>(value)) {
      using Op = types::NonStringOp;
      if (op.index() == Op::GetTypeIndex<types::Eq>() ||
          op.index() == Op::GetTypeIndex<types::Ge>() ||
          op.index() == Op::GetTypeIndex<types::Gt>()) {
        return ConversionResult::kEmpty;
      }
      PERFETTO_DCHECK(op.index() == Op::GetTypeIndex<types::Ne>() ||
                      op.index() == Op::GetTypeIndex<types::Le>() ||
                      op.index() == Op::GetTypeIndex<types::Lt>());
      return ConversionResult::kNoChange;
    }

    PERFETTO_DCHECK(std::holds_alternative<nullptr_t>(value));

    // Nulls always compare false to any value (including other nulls),
    // regardless of the operator.
    return ConversionResult::kEmpty;
  }

  PERFETTO_ALWAYS_INLINE static ConversionResult StringValueConvert(
      const FilterSpec::Value& value,
      const types::StringOp& op,
      const char*& out) {
    if (PERFETTO_LIKELY(std::holds_alternative<const char*>(value))) {
      out = base::unchecked_get<const char*>(value);
      return ConversionResult::kContinue;
    }
    if (std::holds_alternative<nullptr_t>(value)) {
      // Nulls always compare false to any value (including other nulls),
      // regardless of the operator.
      return ConversionResult::kEmpty;
    }
    if (std::holds_alternative<int64_t>(value) ||
        std::holds_alternative<double>(value)) {
      using Op = types::StringOp;
      switch (op.index()) {
        case Op::GetTypeIndex<types::Eq>():
        case Op::GetTypeIndex<types::Ge>():
        case Op::GetTypeIndex<types::Gt>():
          return ConversionResult::kNoChange;
        case Op::GetTypeIndex<types::Ne>():
        case Op::GetTypeIndex<types::Le>():
        case Op::GetTypeIndex<types::Lt>():
        case Op::GetTypeIndex<types::Glob>():
        case Op::GetTypeIndex<types::Regex>():
        default:
          return ConversionResult::kEmpty;
      }
    }
    PERFETTO_FATAL("Invalid filter spec value");
  }

  template <typename T>
  PERFETTO_ALWAYS_INLINE void WriteReg(reg::WriteHandle<T> reg, T value) {
    registers_[reg.index] = std::move(value);
  }

  template <typename T>
  PERFETTO_ALWAYS_INLINE T& Reg(reg::RwHandle<T> reg) {
    return base::unchecked_get<T>(registers_[reg.index]);
  }
  template <typename T>
  PERFETTO_ALWAYS_INLINE const T& Reg(reg::ReadHandle<T> reg) const {
    return base::unchecked_get<T>(registers_[reg.index]);
  }
  template <typename T>
  PERFETTO_ALWAYS_INLINE const T& Reg(reg::RwHandle<T> reg) const {
    return base::unchecked_get<T>(registers_[reg.index]);
  }
  template <typename T>
  PERFETTO_ALWAYS_INLINE T* MaybeReg(const reg::WriteHandle<T>& reg) {
    if (std::holds_alternative<T>(registers_[reg.index])) {
      return &base::unchecked_get<T>(registers_[reg.index]);
    }
    return nullptr;
  }

  bytecode::BytecodeVector bytecode_;
  std::array<reg::Value, 64> registers_;
  Memory memory_;

  std::array<FilterSpec::Value, 16> filter_values_;
  uint32_t filter_value_count_;
  const Column* columns_;
  const StringPool* spool_;
};

class CursorImpl {
 public:
  CursorImpl(const QueryPlan& plan,
             const Column* columns,
             const StringPool* spool)
      : interpreter_(plan.bytecode,
                     plan.init.memory_init,
                     plan.init.filter_value_count,
                     columns,
                     spool),
        init_(plan.init),
        spool_(spool) {}

  PERFETTO_ALWAYS_INLINE void Execute() {
    const auto& reg = interpreter_.Execute(init_.output_register);
    pos_ = reg.b;
    end_ = reg.e;
  }

  PERFETTO_ALWAYS_INLINE auto GetFilterValues() {
    return interpreter_.GetFilterValues();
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
    using C = types::Content;
    switch (c.spec.content.index()) {
      case C::GetTypeIndex<types::Identity>():
        visitor.Column(idx);
        break;
      case C::GetTypeIndex<types::Uint32>():
        visitor.Column(c.storage.udata<types::Uint32>()[idx]);
        break;
      case C::GetTypeIndex<types::Int32>():
        visitor.Column(c.storage.udata<types::Int32>()[idx]);
        break;
      case C::GetTypeIndex<types::Int64>():
        visitor.Column(c.storage.udata<types::Int64>()[idx]);
        break;
      case C::GetTypeIndex<types::Double>():
        visitor.Column(c.storage.udata<types::Double>()[idx]);
        break;
      case C::GetTypeIndex<types::String>():
        visitor.Column(spool_->Get(c.storage.udata<types::String>()[idx]));
        break;
      default:
        PERFETTO_FATAL("Invalid storage spec");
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

  std::string Serialize() const { return impl_.Serialize(); }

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
           const StringPool* spool)
        : impl_(plan, columns, spool) {}

    PERFETTO_ALWAYS_INLINE void Execute() { impl_.Execute(); }

    using FilterValues = std::pair<FilterSpec::Value*, FilterSpec::Value*>;
    PERFETTO_ALWAYS_INLINE FilterValues GetFilterValues() {
      return impl_.GetFilterValues();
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

  Dataframe(const std::vector<ColumnSpec>&, const StringPool* string_pool);

  Dataframe(const Dataframe&) = delete;
  Dataframe& operator=(const Dataframe&) = delete;

  Dataframe(Dataframe&&) = default;
  Dataframe& operator=(Dataframe&&) = default;

  std::optional<QueryPlan> PlanQuery(std::vector<FilterSpec>& specs,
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
      using N = types::Nullability;
      switch (col.spec.nullability.index()) {
        case N::GetTypeIndex<types::NonNull>():
          break;
        case N::GetTypeIndex<types::SparseNull>():
        case N::GetTypeIndex<types::DenseNull>():
          BitVector* bv = col.overlay.GetNullBitVector();
          if (std::holds_alternative<nullptr_t>(values[i])) {
            bv->push_back(false);
            continue;
          }
          bv->push_back(true);
          break;
      }
      using C = types::Content;
      switch (col.spec.content.index()) {
        case C::GetTypeIndex<types::Double>():
          col.storage.uget<types::Double>().push_back(
              base::unchecked_get<double>(values[i]));
          break;
        case C::GetTypeIndex<types::Int64>():
          col.storage.uget<types::Int64>().push_back(
              base::unchecked_get<int64_t>(values[i]));
          break;
        case C::GetTypeIndex<types::Int32>():
          col.storage.uget<types::Int32>().push_back(
              base::unchecked_get<int32_t>(values[i]));
          break;
        case C::GetTypeIndex<types::Uint32>():
          col.storage.uget<types::Uint32>().push_back(
              base::unchecked_get<uint32_t>(values[i]));
          break;
        case C::GetTypeIndex<types::Identity>():
          ++col.storage.uget<types::Identity>().size;
          break;
        case C::GetTypeIndex<types::String>(): {
          auto& storage = col.storage.uget<types::String>();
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
        default:
          PERFETTO_FATAL("Invalid storage spec");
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

#endif  // SRC_TRACE_PROCESSOR_DATAFRAME_DF_FULL_H_
