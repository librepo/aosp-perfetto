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

#ifndef SRC_TRACE_PROCESSOR_DB_TYPED_COLUMN_INTERNAL_H_
#define SRC_TRACE_PROCESSOR_DB_TYPED_COLUMN_INTERNAL_H_

#include "src/trace_processor/db/column.h"

namespace perfetto {
namespace trace_processor {
namespace tc_internal {

// Serializer converts between the "public" type used by the rest of trace
// processor and the type we store in the SparseVector.
template <typename T, typename Enabled = void>
struct Serializer {
  using ser_t = T;
  using de_t = T;

  static ser_t Serialize(de_t value) { return value; }
  static de_t Deserialize(ser_t value) { return value; }

  static base::Optional<ser_t> Serialize(base::Optional<de_t> value) {
    return value;
  }
  static base::Optional<de_t> Deserialize(base::Optional<ser_t> value) {
    return value;
  }
};

template <typename T>
using is_id = std::is_base_of<BaseId, T>;

// Specialization of Serializer for id types.
template <typename T>
struct Serializer<T, typename std::enable_if<is_id<T>::value>::type> {
  using ser_t = uint32_t;
  using de_t = T;

  static ser_t Serialize(de_t value) { return value.value; }
  static de_t Deserialize(ser_t value) { return T{value}; }

  static base::Optional<ser_t> Serialize(base::Optional<de_t> value) {
    return value ? base::make_optional(Serialize(*value)) : base::nullopt;
  }
  static base::Optional<de_t> Deserialize(base::Optional<ser_t> value) {
    return value ? base::make_optional(Deserialize(*value)) : base::nullopt;
  }
};

// Specialization of Serializer for StringPool types.
template <>
struct Serializer<StringPool::Id> {
  using ser_t = StringPool::Id;
  using de_t = StringPool::Id;

  static ser_t Serialize(de_t value) { return value; }
  static de_t Deserialize(ser_t value) { return value; }

  static ser_t Serialize(base::Optional<de_t> value) {
    // Since StringPool::Id == 0 is always treated as null, rewrite
    // base::nullopt -> 0 to remove an extra check at filter time for
    // base::nullopt. Instead, that code can assume that the SparseVector
    // layer always returns a valid id and can handle the nullability at the
    // stringpool level.
    // TODO(lalitm): remove this special casing if we migrate all tables over
    // to macro tables and find that we can remove support for null stringids
    // in the stringpool.
    return value ? Serialize(*value) : StringPool::Id::Null();
  }
  static base::Optional<ser_t> Deserialize(base::Optional<de_t>) {
    PERFETTO_FATAL("Should never be storing optional StringPool ids");
  }
};

// TypeHandler (and it's specializations) allow for specialied handling of
// functions of a TypedColumn based on what is being stored inside.
// Default implementation of TypeHandler.
template <typename T, typename Enable = void>
struct TypeHandler {
  static constexpr bool is_optional = false;

  using type = T;

  static bool Equals(T a, T b) {
    // We need to use equal_to here as it could be T == double and because we
    // enable all compile time warnings, we will get complaints if we just use
    // a == b.
    return std::equal_to<T>()(a, b);
  }
};

// Specialization for Optional types.
template <typename T>
struct TypeHandler<base::Optional<T>> {
  static constexpr bool is_optional = true;

  using type = T;

  static bool Equals(base::Optional<T> a, base::Optional<T> b) {
    // We need to use equal_to here as it could be T == double and because we
    // enable all compile time warnings, we will get complaints if we just use
    // a == b. This is the same reason why we can't also just use equal_to using
    // a and b directly because the optional implementation of equality uses
    // == which again causes complaints.
    return a.has_value() == b.has_value() &&
           (!a.has_value() || std::equal_to<T>()(*a, *b));
  }
};

// Specialization for Optional<StringId> types.
template <>
struct TypeHandler<base::Optional<StringPool::Id>> {
  // is_optional is set to false since we convert base::nullopt ->
  // StringPool::Id::Null (see Serializer<StringPool> above).
  static constexpr bool is_optional = false;

  using type = StringPool::Id;

  static bool Equals(base::Optional<StringPool::Id> a,
                     base::Optional<StringPool::Id> b) {
    // To match our handling of treating base::nullopt ==
    // StringPool::Id::Null(), ensure that they both compare equal to each
    // other.
    return a == b || (!a && b->is_null()) || (!b && a->is_null());
  }
};

}  // namespace tc_internal
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_TYPED_COLUMN_INTERNAL_H_
