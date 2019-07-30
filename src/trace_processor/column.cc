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

#include "src/trace_processor/column.h"

namespace perfetto {
namespace trace_processor {

Column::Column(const char* name, std::deque<uint32_t>* storage, Table* table)
    : Column(name, table, ColumnType::kUint32) {
  uint32_storage_ = storage;
}

Column::Column(const char* name, std::deque<int64_t>* storage, Table* table)
    : Column(name, table, ColumnType::kInt64) {
  int64_storage_ = storage;
}

Column::Column(const char* name, std::deque<RefType>* storage, Table* table)
    : Column(name, table, ColumnType::kRefType) {
  ref_type_storage_ = storage;
}

Column::Column(const char* name, Table* table, ColumnType type)
    : name_(name), table_(table), type_(type) {
  // TODO(lalitm): use this when RowMap is introduced.
  base::ignore_result(table_);
}

const NumericColumn<uint32_t>& Column::AsUint32() const {
  PERFETTO_CHECK(type_ == ColumnType::kUint32);
  return *static_cast<const NumericColumn<uint32_t>*>(this);
}

}  // namespace trace_processor
}  // namespace perfetto
