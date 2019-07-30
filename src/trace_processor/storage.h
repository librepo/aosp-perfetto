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

#ifndef SRC_TRACE_PROCESSOR_STORAGE_H_
#define SRC_TRACE_PROCESSOR_STORAGE_H_

#include <stddef.h>
#include <string.h>
#include <deque>
#include <vector>

#include "perfetto/base/compiler.h"
#include "src/trace_processor/trace_storage.h"

namespace perfetto {
namespace trace_processor {

enum ColumnType {
  kUint32,
  kInt64,
  kDouble,

  // TODO(lalitm): these legacy types should eventually be removed.
  kRefType
};

class Table;

class Column {
 public:
  Column(const char* name, std::deque<int64_t>* storage, Table* table)
      : Column(name, table, ColumnType::kInt64) {
    int64_storage_ = storage;
  }

  Column(const char* name, std::deque<uint32_t>* storage, Table* table)
      : Column(name, table, ColumnType::kUint32) {
    uint32_storage_ = storage;
  }

  Column(const char* name, std::deque<double>* storage, Table* table)
      : Column(name, table, ColumnType::kDouble) {
    double_storage_ = storage;
  }

  Column(const char* name, std::deque<RefType>* storage, Table* table)
      : Column(name, table, ColumnType::kRefType) {
    ref_type_storage_ = storage;
  }

  const char* name() const { return name_; }

  uint32_t Size() const {
    switch (type_) {
      case ColumnType::kUint32:
        return static_cast<uint32_t>(uint32_storage_->size());
      case ColumnType::kInt64:
        return static_cast<uint32_t>(int64_storage_->size());
      case ColumnType::kDouble:
        return static_cast<uint32_t>(double_storage_->size());
      case ColumnType::kRefType:
        return static_cast<uint32_t>(ref_type_storage_->size());
    }
    PERFETTO_FATAL("Invalid type");
  }

 protected:
  const std::deque<uint32_t>* uint32_storage_ = nullptr;
  const std::deque<int64_t>* int64_storage_ = nullptr;
  const std::deque<double>* double_storage_ = nullptr;

  const std::deque<RefType>* ref_type_storage_ = nullptr;

 private:
  Column(const char* name, Table* table, ColumnType type)
      : name_(name), table_(table), type_(type) {
    // TODO(lalitm): use this when RowMap is introduced.
    perfetto::base::ignore_result(table_);
  }

  const char* name_ = nullptr;
  Table* table_ = nullptr;
  ColumnType type_;
};

class Table {
 public:
  Table() = default;

  Table(const Table&) = delete;
  Table& operator=(const Table&) = delete;
  Table(Table&&) noexcept = delete;
  Table& operator=(Table&&) = delete;

  const Column& Get(uint32_t idx) const {
    PERFETTO_DCHECK(idx < columns_.size());
    return columns_[idx];
  }

  uint32_t size() const { return Get(0).Size(); }

 protected:
  std::vector<Column> columns_;
};

#define PERFETTO_TP_TABLE_ENUM(name, ...) name,

#define PERFETTO_TP_TABLE_CONSTRUCTOR(name, ...) \
  columns_.emplace_back(#name, &name##_storage_, this);

#define PERFETTO_TP_TABLE_ADD_ARGS(name, type, ...) type name,

#define PERFETTO_TP_TABLE_ADD_STMT(name, ...) \
  name##_storage_.emplace_back(name);

#define PERFETTO_TP_TABLE_ACCESSOR(name, col_type, setter, ...)               \
  const std::deque<col_type>& name() const { return name##_storage_; }        \
  const Column& name##_column() const {                                       \
    return Get(static_cast<uint32_t>(ColumnIndex::name));                     \
  }                                                                           \
                                                                              \
  template <bool set = setter, typename = typename std::enable_if<set>::type> \
  void set_##name(uint32_t row, col_type value) {                             \
    name##_storage_[row] = value;                                             \
  }

#define PERFETTO_TP_TABLE_STORAGE(name, type, ...) \
  std::deque<type> name##_storage_;

// clang-format off
#define PERFETTO_TP_TABLE(table_type, table_name, SCHEMA)                     \
 public:                                                                      \
  class table_type : public Table {                                           \
   public:                                                                    \
    table_type() : Table(){SCHEMA(PERFETTO_TP_TABLE_CONSTRUCTOR)}             \
                                                                              \
    uint32_t Add(SCHEMA(PERFETTO_TP_TABLE_ADD_ARGS)                           \
                 std::nullptr_t = nullptr) {                                  \
      SCHEMA(PERFETTO_TP_TABLE_ADD_STMT)                                      \
      return size() - 1;                                                      \
    }                                                                         \
                                                                              \
    SCHEMA(PERFETTO_TP_TABLE_ACCESSOR)                                        \
                                                                              \
   private:                                                                   \
    enum class ColumnIndex : uint32_t {                                       \
      SCHEMA(PERFETTO_TP_TABLE_ENUM)                                          \
      kNumCols                                                                \
    };                                                                        \
                                                                              \
    SCHEMA(PERFETTO_TP_TABLE_STORAGE)                                         \
  };                                                                          \
                                                                              \
  const table_type& table_name() const { return table_name##_; }              \
                                                                              \
 private:                                                                     \
  table_type table_name##_;
// clang-format on

// clang-format off
#define PERFETTO_TP_SLICES_SCHEMA(C)                \
  C(timestamp,       int64_t,  false /* setter */) \
  C(duration,        int64_t,  true  /* setter */) \
  C(ref,             double,   false /* setter */) \
  C(ref_type,        RefType,  false /* setter */) \
  C(category,        StringId, false /* setter */) \
  C(name,            StringId, false /* setter */) \
  C(depth,           uint32_t, false /* setter */) \
  C(stack_id,        int64_t,  true  /* setter */) \
  C(parent_stack_id, int64_t,  false /* setter */) \
  C(arg_set_id,      ArgSetId, true  /* setter */)
// clang-format on

class Storage {
  PERFETTO_TP_TABLE(NestableSlices, nestable_slices, PERFETTO_TP_SLICES_SCHEMA)
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_STORAGE_H_
