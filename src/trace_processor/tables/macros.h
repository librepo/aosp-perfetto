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

#ifndef SRC_TRACE_PROCESSOR_TABLES_MACROS_H_
#define SRC_TRACE_PROCESSOR_TABLES_MACROS_H_

#include "src/trace_processor/db/table.h"

namespace perfetto {
namespace trace_processor {

// Basic macros for extracting column info from a schema.
#define PERFETTO_TP_NOOP(...)
#define PERFETTO_TP_TYPE_COMMA(type, name) type,
#define PERFETTO_TP_NAME_COMMA(type, name) name,
#define PERFETTO_TP_TYPE_NAME_COMMA(type, name) type name,

// Constructs the column in the Table constructor.
#define PERFETTO_TP_TABLE_CONSTRUCTOR_COLUMN(type, name)        \
  columns_.emplace_back(#name, &name##_, this, columns_.size(), \
                        row_maps_.size() - 1);

// Defines the member variable in the Table.
#define PERFETTO_TP_TABLE_MEMBER(type, name) SparseVector<type> name##_;

// Inserts the a value into the corresponding column
#define PERFETTO_TP_INSERT(type, name) name##_.Append(name);

// Defines the accessor for a column.
#define PERFETTO_TP_TABLE_COL_ACCESSOR(type, name)             \
  const Column& name() const {                                 \
    return columns_[static_cast<uint32_t>(ColumnIndex::name)]; \
  }

// The main macro used to define storage backed tables.
// To define a table with name SubTable which has parent ParentTable and columns
// int64_t ts, int64_t dur, StringId str you should use the macro as follows:
//
// #define PERFETTO_TP_SUB_TABLE_SCHEMA(C, P) \
//   PERFETTO_TP_PARENT_TABLE_SCHEMA(P, P) \
//   C(int64_t, ts) \
//   C(int64_t, dur) \
//   C(StringId, str)
// PERFETTO_TP_TABLE(SubTable, ParentTable, PERFETTO_TP_SUB_TABLE_SCHEMA);
//
// The above assumes that the schema definition of ParentTable is named
// PERFETTO_TP_PARENT_TABLE_SCHEMA.
#define PERFETTO_TP_TABLE(class_name, parent_class_name, SCHEMA)            \
  class class_name : public Table {                                         \
   public:                                                                  \
    class_name(parent_class_name* parent)                                   \
        : Table(static_cast<Table*>(parent)), parent_(parent) {             \
      if (!parent) {                                                        \
        columns_.emplace_back(                                              \
            Column::IdColumn(this, static_cast<uint32_t>(columns_.size()),  \
                             static_cast<uint32_t>(row_maps_.size()) - 1)); \
      }                                                                     \
      row_maps_.emplace_back(BitVector());                                  \
      SCHEMA(PERFETTO_TP_TABLE_CONSTRUCTOR_COLUMN, PERFETTO_TP_NOOP)        \
    }                                                                       \
                                                                            \
    uint32_t Insert(SCHEMA(PERFETTO_TP_TYPE_NAME_COMMA,                     \
                           PERFETTO_TP_TYPE_NAME_COMMA)                     \
                        std::nullptr_t = nullptr) {                         \
      uint32_t id = InsertParent(                                           \
          SCHEMA(PERFETTO_TP_NOOP, PERFETTO_TP_NAME_COMMA) parent_);        \
      row_maps_[row_maps_.size() - 1].Add(size_++);                         \
      SCHEMA(PERFETTO_TP_INSERT, PERFETTO_TP_NOOP)                          \
      return id;                                                            \
    }                                                                       \
                                                                            \
    SCHEMA(PERFETTO_TP_TABLE_COL_ACCESSOR, PERFETTO_TP_TABLE_COL_ACCESSOR)  \
                                                                            \
   private:                                                                 \
    enum class ColumnIndex : uint32_t {                                     \
      id,                                                                   \
      SCHEMA(PERFETTO_TP_NAME_COMMA, PERFETTO_TP_NAME_COMMA) kNumCols       \
    };                                                                      \
                                                                            \
    template <typename T,                                                   \
              typename std::enable_if<                                      \
                  std::is_base_of<Table, T>::value>::type* = nullptr>       \
    uint32_t InsertParent(SCHEMA(PERFETTO_TP_NOOP,                          \
                                 PERFETTO_TP_TYPE_NAME_COMMA) T* parent) {  \
      uint32_t id = parent->Insert(                                         \
          SCHEMA(PERFETTO_TP_NOOP, PERFETTO_TP_NAME_COMMA) nullptr);        \
      for (uint32_t i = 0; i < parent->row_maps().size(); ++i) {            \
        row_maps_[i].Add(parent->row_maps()[i].Last());                     \
      }                                                                     \
      return id;                                                            \
    }                                                                       \
                                                                            \
    uint32_t InsertParent(SCHEMA(PERFETTO_TP_NOOP,                          \
                                 PERFETTO_TP_TYPE_COMMA) void*) {           \
      return size();                                                        \
    }                                                                       \
                                                                            \
    parent_class_name* parent_;                                             \
    SCHEMA(PERFETTO_TP_TABLE_MEMBER, PERFETTO_TP_NOOP)                      \
  }

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_MACROS_H_
