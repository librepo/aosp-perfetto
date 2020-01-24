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

#ifndef SRC_TRACE_PROCESSOR_DB_TYPED_COLUMN_H_
#define SRC_TRACE_PROCESSOR_DB_TYPED_COLUMN_H_

#include "src/trace_processor/db/column.h"

namespace perfetto {
namespace trace_processor {

// Represents a column containing ids.
template <typename Id>
struct IdColumn : public Column {
  Id operator[](uint32_t row) const { return Id(row_map().Get(row)); }
  base::Optional<uint32_t> IndexOf(Id id) const {
    return row_map().IndexOf(id.value);
  }

  // Helper functions to create constraints for the given value.
  Constraint eq(uint32_t v) const { return eq_value(SqlValue::Long(v)); }
  Constraint gt(uint32_t v) const { return gt_value(SqlValue::Long(v)); }
  Constraint lt(uint32_t v) const { return lt_value(SqlValue::Long(v)); }
  Constraint ne(uint32_t v) const { return ne_value(SqlValue::Long(v)); }
  Constraint ge(uint32_t v) const { return ge_value(SqlValue::Long(v)); }
  Constraint le(uint32_t v) const { return le_value(SqlValue::Long(v)); }
};

// Helper function for checking if a type is arithmetic and enabling a SFINAE
// specialization on that.
template <typename S>
using EnableIfArithmetic =
    typename std::enable_if<std::is_arithmetic<S>::value>::type;

// TypedColumn<T>
//
// Introduction:
// TypedColumn exists to allow efficient access to the data in a Column without
// having to go through dynamic type checking. There are two main reasons for
// this:
// 1. Performance: dynamic type checking is not free and so if this is used
//    in a particularily hot codepath, the typechecking can be a significant
//    overhead.
// 2. Ergonomics: having to convert back andforth from/to SqlValue causes
//    signifcant clutter in parts of the code which can already be quite hard
//    to follow (e.g. trackers like StackProfileTracker which perform cross
//    checking of various ids).
//
// Implementation:
// The implementations of TypedColumn below are organised in a particular way
// to maximise performance and code reuse:
//  * We completely avoid virtual function calls - using them would be
//    worse than relying on the dynamic type checking of Column.
//  * At the cost of some esoteric C++ templating, we choose to maximise reuse
//    of code. Many of these functions can be subtle and writing them multiple
//    times (or more likely copy/pasting them) several times will definitely
//    lead to tricky bugs.
//
// Concretely, we have the following hierarchy of classes:
//  TypedColumnBase (level 0)
//   |
//   |--> TypedColumnNullableBase (level 1)
//   |     |-> TypedColumnArithmeticBase (level 2)
//   |     |    |-> TypedColumn<ArithmeticType> (level 3)
//   |     |
//   |     |-> TypedColumn<StringPool::Id> (level 2)
//   |          |-> TypedColumn<base::Optional<StringPool::Id>> (level 3)
//   |
//   |--> TypedColumnNonNullBase (level 1)
//   |     |-> TypedColumnArithmeticBase (level 2)
//   |          |-> TypedColumn<base::Optional<ArithmeticType>> (level 3)
//
// Each of the classes has more specific documentation so those can be found
// below.
template <typename T, typename Selector = void>
struct TypedColumn {};  // See documation above + specialisations below.

// Level 0: base class for all implementation

// This class contains all the functions which do not care about nullability and
// the exact typing of what they are working with.
template <typename T, typename S>
struct TypedColumnBase : public Column {
  using StoredType = S;

  // Sets the data in the column at index |row|.
  void Set(uint32_t row, S v) {
    mutable_sparse_vector<S>()->Set(row_map().Get(row), v);
  }

  // Inserts the value at the end of the column.
  void Append(T v) { mutable_sparse_vector<S>()->Append(v); }

  // Returns the row containing the given value in the Column.
  base::Optional<uint32_t> IndexOf(S v) const { return IndexOf(ToSqlValue(v)); }

  std::vector<T> ToVectorForTesting() const {
    std::vector<T> result(row_map().size());
    for (uint32_t i = 0; i < row_map().size(); ++i)
      result[i] = (*this)[i];
    return result;
  }
};

// Level 1: nullability handling

// This class contains functions for columns which contain nullable data.
template <typename T>
struct TypedColumnNullableBase : public TypedColumnBase<base::Optional<T>, T> {
  // Returns the data in the column at index |row|.
  base::Optional<T> operator[](uint32_t row) const {
    return Column::sparse_vector<T>().Get(this->row_map().Get(row));
  }

  // Implements equality between two items of type |T|.
  static bool Equals(base::Optional<T> a, base::Optional<T> b) {
    // We need to use equal_to here as it could be T == double and because we
    // enable all compile time warnings, we will get complaints if we just use
    // a == b. This is the same reason why we can't also just use equal_to using
    // a and b directly because the optional implementation of equality uses
    // == which again causes complaints.
    return a.has_value() == b.has_value() &&
           (!a.has_value() || std::equal_to<T>()(*a, *b));
  }

  // Encodes the default flags for a column of the current type.
  static constexpr uint32_t default_flags() { return Column::Flag::kNoFlag; }
};

// This class contains functions for columns which have non-null data.
template <typename T>
struct TypedColumnNonNullBase : public TypedColumnBase<T, T> {
  // Returns the data in the column at index |row|.
  T operator[](uint32_t row) const {
    return Column::sparse_vector<T>().GetNonNull(Column::row_map().Get(row));
  }

  // Implements equality between two items of type |T|.
  static bool Equals(T a, T b) {
    // We need to use equal_to here as it could be T == double and because we
    // enable all compile time warnings, we will get complaints if we just use
    // a == b.
    return std::equal_to<T>()(a, b);
  }

  // Encodes the default flags for a column of the current type.
  static constexpr uint32_t default_flags() { return Column::Flag::kNonNull; }
};

// Level 2: type handling.

// This class contains functions for columns which have arithmetic types.
template <typename NullBase>
struct TypedColumnArithmeticBase : public NullBase {
  using S = typename NullBase::StoredType;

  // Helper functions to create constraints for the given value.
  Constraint eq(S v) const { return Column::eq_value(ToSqlValue(v)); }
  Constraint gt(S v) const { return Column::gt_value(ToSqlValue(v)); }
  Constraint lt(S v) const { return Column::lt_value(ToSqlValue(v)); }
  Constraint ne(S v) const { return Column::ne_value(ToSqlValue(v)); }
  Constraint ge(S v) const { return Column::ge_value(ToSqlValue(v)); }
  Constraint le(S v) const { return Column::le_value(ToSqlValue(v)); }

 private:
  // Converts a value of a supported type to an SqlValue.
  static SqlValue ToSqlValue(S value) {
    if (std::is_same<S, double>::value) {
      return SqlValue::Double(value);
    } else if (std::is_convertible<S, int64_t>::value) {
      return SqlValue::Long(value);
    }
    PERFETTO_FATAL("Invalid type");
  }
};

// Level 3: Concrete specializations of TypedColumn.

// TypedColumn implementation for non-null arithmetic types.
template <typename T>
struct TypedColumn<T, EnableIfArithmetic<T>>
    : public TypedColumnArithmeticBase<TypedColumnNonNullBase<T>> {};

// TypedColumn implementation for nullable arithmetic types.
template <typename T>
struct TypedColumn<base::Optional<T>, EnableIfArithmetic<T>>
    : public TypedColumnArithmeticBase<TypedColumnNullableBase<T>> {};

// TypedColumn implementation for string types.
// All string in trace processor are stored in a StringPool so we actually
// store the StringPool ids in the SparseVector. This specialization
// contains methods which allow you to work with actual strings as well as
// StringPool ids.
template <>
struct TypedColumn<StringPool::Id>
    : public TypedColumnNonNullBase<StringPool::Id> {
  // Returns the row containing the given value in the Column.
  base::Optional<uint32_t> IndexOf(NullTermStringView v) const {
    return Column::IndexOf(SqlValue::String(v.c_str()));
  }

  // Helper functions to create constraints for the given value.
  Constraint eq(const char* v) const { return eq_value(SqlValue::String(v)); }
  Constraint gt(const char* v) const { return gt_value(SqlValue::String(v)); }
  Constraint lt(const char* v) const { return lt_value(SqlValue::String(v)); }
  Constraint ne(const char* v) const { return ne_value(SqlValue::String(v)); }
  Constraint ge(const char* v) const { return ge_value(SqlValue::String(v)); }
  Constraint le(const char* v) const { return le_value(SqlValue::String(v)); }
};

// TypedColumn implementation for (nullable) string types.
//
// Nullability of strings is handled within the StringPool itself (using id ==
// StringPoolId::Null()) rather than using the SparseVector null handling.
// However, table authors often want explicit notion of nullability on tables
// and this class allows for them to document that.
//
// This class proxies between base::Optional<StringPool::Id> and StringPool::Id
// to make using both equivalent.
template <>
struct TypedColumn<base::Optional<StringPool::Id>>
    : public TypedColumn<StringPool::Id> {
  void Append(base::Optional<StringPool::Id> v) {
    // Since StringPool::Id == 0 is always treated as null, rewrite
    // base::nullopt -> 0 to remove an extra check at filter time for
    // base::nullopt. Instead, that code can assume that the SparseVector
    // layer always returns a valid id and can handle the nullability at the
    // stringpool level.
    // TODO(lalitm): remove this special casing if we migrate all tables over
    // to macro tables and find that we can remove support for null stringids
    // in the stringpool.
    return TypedColumn<StringPool::Id>::Append(v ? *v : StringPool::Id::Null());
  }

  static bool Equals(base::Optional<StringPool::Id> a,
                     base::Optional<StringPool::Id> b) {
    // Ensure that base::nullopt == StringPool::Id::Null().
    return a == b || (!a && b->is_null()) || (!b && a->is_null());
  }
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_TYPED_COLUMN_H_
