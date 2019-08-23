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

#include <type_traits>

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

// Abstract table for tables produced using macros.
// This class is used to simplify the macro as much as possible to allow for
// better IDE support and comprehension.
template <typename P>
class MacroTable : public Table {
 protected:
  template <typename T>
  using is_table =
      typename std::enable_if<std::is_base_of<Table, T>::value>::type;

  MacroTable(P* parent) : Table(static_cast<Table*>(parent)), parent_(parent) {
    if (!parent) {
      // If there's no parent table, this table becomes the new root for a
      // heirarchy so should have a id column.
      columns_.emplace_back(
          Column::IdColumn(this, static_cast<uint32_t>(columns_.size()),
                           static_cast<uint32_t>(row_maps_.size()) - 1));
    }
    // Adds the row map which will be referred to by all columns in the table.
    row_maps_.emplace_back(BitVector());
  }

  // Together, the following two functions act as the "base" case and
  // "recursive" case for insertion of a row in to the table. For the "base"
  // case, we expect the parent type of the void* and no ther arguments wheras
  // the recursive case calls Insert on the parent table.
  uint32_t InsertParent(void*, std::nullptr_t) { return size(); }

  template <typename T, typename... Us, is_table<T>* = nullptr>
  uint32_t InsertParent(T* parent, Us... args) {
    uint32_t id = parent->Insert(args...);
    for (uint32_t i = 0; i < parent->row_maps().size(); ++i) {
      const RowMap& parent_rm = parent->row_maps()[i];
      row_maps_[i].Add(parent_rm.Get(parent_rm.size() - 1));
    }
    return id;
  }

  // Indirection layer which performs the recursive insert and then updates
  // the row map in preperation for the insert into each column.
  template <typename... Us>
  uint32_t TemplateInsert(Us... args) {
    uint32_t id = InsertParent(parent_, args...);
    row_maps_.back().Add(size_++);
    return id;
  }

  P* parent_;
};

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
#define PERFETTO_TP_TABLE(class_name, parent_class_name, SCHEMA)           \
  class class_name : public MacroTable<parent_class_name> {                \
   public:                                                                 \
    class_name(parent_class_name* parent) : MacroTable(parent) {           \
      SCHEMA(PERFETTO_TP_TABLE_CONSTRUCTOR_COLUMN, PERFETTO_TP_NOOP);      \
    }                                                                      \
                                                                           \
    uint32_t Insert(SCHEMA(PERFETTO_TP_TYPE_NAME_COMMA,                    \
                           PERFETTO_TP_TYPE_NAME_COMMA)                    \
                        std::nullptr_t = nullptr) {                        \
      uint32_t id = TemplateInsert(                                        \
          SCHEMA(PERFETTO_TP_NOOP, PERFETTO_TP_NAME_COMMA) nullptr);       \
      SCHEMA(PERFETTO_TP_INSERT, PERFETTO_TP_NOOP);                        \
      return id;                                                           \
    }                                                                      \
                                                                           \
    SCHEMA(PERFETTO_TP_TABLE_COL_ACCESSOR, PERFETTO_TP_TABLE_COL_ACCESSOR) \
                                                                           \
   private:                                                                \
    enum class ColumnIndex : uint32_t {                                    \
      id,                                                                  \
      SCHEMA(PERFETTO_TP_NAME_COMMA, PERFETTO_TP_NAME_COMMA) kNumCols      \
    };                                                                     \
                                                                           \
    SCHEMA(PERFETTO_TP_TABLE_MEMBER, PERFETTO_TP_NOOP)                     \
  }

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_MACROS_H_
