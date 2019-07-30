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

#ifndef SRC_TRACE_PROCESSOR_COLUMN_H_
#define SRC_TRACE_PROCESSOR_COLUMN_H_

#include <stdint.h>
#include <string.h>
#include <deque>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"

namespace perfetto {
namespace trace_processor {

enum class ColumnType {
  kUint32,
  kInt64,

  // TODO(lalitm): these legacy types should eventually be removed.
  kRefType
};

// TODO(lalitm): this should eventually be removed or at least moved out of
// this file when the dependency of Column on RefType is broken.
enum RefType {
  kRefNoRef = 0,
  kRefUtid = 1,
  kRefCpuId = 2,
  kRefIrq = 3,
  kRefSoftIrq = 4,
  kRefUpid = 5,
  kRefGpuId = 6,
  kRefTrack = 7,
  kRefMax
};

class Table;

template <typename T>
class NumericColumn;

// A read-only, named, strongly-typed vector of data in a table.
// Columns are used for a few purposes:
// 1) to erase the type of the underlying storage.
// 2) to act as a non-owning wrapper around the actual data structure holding
//    the data.
// 3) to pick out subsets of the underlying data (i.e. filter) without
//    materializing the subset.
// Note: Columns are never "free" but instead always associated with a table.
// See: the Table class for more details about how Column is used in practice.
class Column {
 public:
  Column(const char* name, std::deque<uint32_t>* storage, Table* table);
  Column(const char* name, std::deque<int64_t>* storage, Table* table);
  Column(const char* name, std::deque<RefType>* storage, Table* table);

  const char* name() const { return name_; }

  uint32_t size() const {
    switch (type_) {
      case ColumnType::kUint32:
        return static_cast<uint32_t>(uint32_storage_->size());
      case ColumnType::kInt64:
        return static_cast<uint32_t>(int64_storage_->size());
      case ColumnType::kRefType:
        return static_cast<uint32_t>(ref_type_storage_->size());
    }
    PERFETTO_FATAL("Invalid type");
  }

  const NumericColumn<uint32_t>& AsUint32() const;

 protected:
  const std::deque<uint32_t>* uint32_storage_ = nullptr;
  const std::deque<int64_t>* int64_storage_ = nullptr;

  const std::deque<RefType>* ref_type_storage_ = nullptr;

  const char* name_ = nullptr;
  Table* table_ = nullptr;
  ColumnType type_;

 private:
  Column(const char* name, Table* table, ColumnType type);
};

template <typename T>
class NumericColumn : public Column {
 public:
  base::Optional<uint32_t> BinaryIndexOf(T value) const {
    auto it = std::lower_bound(storage().begin(), storage().end(), value);
    if (it != storage().end() && *it == value) {
      return static_cast<uint32_t>(std::distance(storage().begin(), it));
    }
    return base::nullopt;
  }

 private:
  template <typename A, typename B>
  using is_same = typename std::enable_if<std::is_same<A, B>::value>::type;

  template <typename U = T, typename = is_same<U, uint32_t>>
  const std::deque<uint32_t>& storage() const {
    return *uint32_storage_;
  }

  template <typename U = T, typename = is_same<U, int64_t>>
  const std::deque<int64_t>& storage() const {
    return *int64_storage_;
  }
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_COLUMN_H_
