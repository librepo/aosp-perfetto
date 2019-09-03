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

// Represents a column containing data with the given type T.
template <typename T>
struct TypedColumn : public Column {};

template <>
struct TypedColumn<base::Optional<uint32_t>> : public Column {
  using StoredType = uint32_t;
  base::Optional<uint32_t> Get(uint32_t row) const { return GetUint32(row); }
};

template <>
struct TypedColumn<uint32_t> : public Column {
  using StoredType = uint32_t;
  uint32_t Get(uint32_t row) const { return *GetUint32(row); }
};

template <>
struct TypedColumn<base::Optional<int64_t>> : public Column {
  using StoredType = int64_t;
  base::Optional<int64_t> Get(uint32_t row) const { return GetInt64(row); }
};

template <>
struct TypedColumn<int64_t> : public Column {
  using StoredType = int64_t;
  int64_t Get(uint32_t row) const { return *GetInt64(row); }
};

template <>
struct TypedColumn<StringPool::Id> : public Column {
  using StoredType = StringPool::Id;
  NullTermStringView Get(uint32_t row) const { return GetString(row); }
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_TYPED_COLUMN_H_
