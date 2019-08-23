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

#ifndef SRC_TRACE_PROCESSOR_TABLES_MACROS_INTERNAL_H_
#define SRC_TRACE_PROCESSOR_TABLES_MACROS_INTERNAL_H_

#include <type_traits>

#include "src/trace_processor/db/table.h"

namespace perfetto {
namespace trace_processor {

// Basic helper macros.
#define PERFETTO_TP_NOOP
#define PERFETTO_TP_NOOP_FN(...)

// Basic macros for extracting class info.
#define PERFETTO_TP_EXTRACT_TABLE_CLASS(class_name, _) class_name
#define PERFETTO_TP_EXTRACT_PARENT_DEFN(_, PARENT_DEFN) PARENT_DEFN

// Basic macros for extracting column info from a schema.
#define PERFETTO_TP_TYPE_COMMA(type, name) type,
#define PERFETTO_TP_NAME_COMMA(type, name) name,
#define PERFETTO_TP_TYPE_NAME_COMMA(type, name) type name,

// Defines the member variable in the Table.
#define PERFETTO_TP_TABLE_MEMBER(type, name) SparseVector<type> name##_;

// Constructs the column in the Table constructor.
#define PERFETTO_TP_TABLE_CONSTRUCTOR_COLUMN(type, name)        \
  columns_.emplace_back(#name, &name##_, this, columns_.size(), \
                        row_maps_.size() - 1);

// Inserts the a value into the corresponding column
#define PERFETTO_TP_COLUMN_APPEND(type, name) name##_.Append(name);

// Defines the accessor for a column.
#define PERFETTO_TP_TABLE_COL_ACCESSOR(type, name)             \
  const Column& name() const {                                 \
    return columns_[static_cast<uint32_t>(ColumnIndex::name)]; \
  }

// Gets the class name from a table definition.
#define PERFETTO_TP_TABLE_CLASS(DEFN) \
  DEFN(PERFETTO_TP_EXTRACT_TABLE_CLASS, PERFETTO_TP_NOOP_FN)

// Gets the parent definition from a table definition.
#define PERFETTO_TP_PARENT_DEFN(DEFN) \
  DEFN(PERFETTO_TP_EXTRACT_PARENT_DEFN, PERFETTO_TP_NOOP_FN)

// Gets the parent class name from a table definition.
#define PERFETTO_TP_PARENT_CLASS(DEFN) \
  PERFETTO_TP_TABLE_CLASS(PERFETTO_TP_PARENT_DEFN(DEFN))

// Invokes FN on each column in the table definition.
#define PERFETTO_TP_TABLE_COLUMN(DEFN, FN) DEFN(PERFETTO_TP_NOOP_FN, FN)

// Invokes FN on each column in the parent definition of the table.
#define PERFETTO_TP_PARENT_COLUMN(DEFN, FN) \
  PERFETTO_TP_TABLE_COLUMN(PERFETTO_TP_PARENT_DEFN(DEFN), FN)

// Invokes FN on both parent and self columns of the table definition.
#define PERFETTO_TP_ALL_COLUMN(DEFN, FN) \
  PERFETTO_TP_PARENT_COLUMN(DEFN, FN)    \
  PERFETTO_TP_TABLE_COLUMN(DEFN, FN)

// Used to define the hidden "parent" of root tables.
#define PERFETTO_TP_ROOT_TABLE_PARENT_DEFN(ctx, C) \
  ctx(void, PERFETTO_TP_NOOP_FN)

// Abstract table for tables produced using macros.
// This class is used to simplify the macro as much as possible to allow for
// better IDE support and comprehension.
template <typename P>
class MacroTable : public Table {
 protected:
  MacroTable(P* parent) : Table(static_cast<Table*>(parent)), parent_(parent) {
    if (!parent) {
      // If there's no parent table, this table becomes the new root for a
      // hierarchy so should have a id column.
      columns_.emplace_back(
          Column::IdColumn(this, static_cast<uint32_t>(columns_.size()),
                           static_cast<uint32_t>(row_maps_.size()) - 1));
    }
    // Adds the row map which will be referred to by all columns in the table.
    row_maps_.emplace_back(BitVector());
  }

  // Indirection layer which performs the recursive insert and then updates
  // the row map in preparation for the insert into each column.
  template <typename... Us>
  uint32_t InsertInternal(Us... args) {
    uint32_t id = InsertParent(parent_, args...);
    row_maps_.back().Add(size_++);
    return id;
  }

 private:
  // Together, the following two functions act as the "base" case and
  // "recursive" case for insertion of a row in to the table. For the "base"
  // case, we expect the parent type of the void* and no ther arguments wheras
  // the recursive case calls Insert on the parent table.
  uint32_t InsertParent(void*, std::nullptr_t) {
    PERFETTO_CHECK(parent_ == nullptr);
    return size();
  }

  template <typename... Us>
  uint32_t InsertParent(Table*, Us... args) {
    PERFETTO_DCHECK(parent_ != nullptr);
    uint32_t id = parent_->Insert(args...);
    for (uint32_t i = 0; i < parent_->row_maps().size(); ++i) {
      const RowMap& parent_rm = parent_->row_maps()[i];
      row_maps_[i].Add(parent_rm.Get(parent_rm.size() - 1));
    }
    return id;
  }

  P* parent_;
};

// For documentation, see PERFETTO_TP_TABLE in macros.h.
#define PERFETTO_TP_TABLE_INTERNAL(class_name, parent_class_name, DEFN)       \
  class class_name : public MacroTable<parent_class_name> {                   \
   public:                                                                    \
    class_name(parent_class_name* parent) : MacroTable(parent) {              \
      PERFETTO_TP_TABLE_COLUMN(DEFN, PERFETTO_TP_TABLE_CONSTRUCTOR_COLUMN);   \
    }                                                                         \
                                                                              \
    uint32_t Insert(PERFETTO_TP_ALL_COLUMN(DEFN, PERFETTO_TP_TYPE_NAME_COMMA) \
                        std::nullptr_t = nullptr) {                           \
      uint32_t id = InsertInternal(                                           \
          PERFETTO_TP_PARENT_COLUMN(DEFN, PERFETTO_TP_NAME_COMMA) nullptr);   \
      PERFETTO_TP_TABLE_COLUMN(DEFN, PERFETTO_TP_COLUMN_APPEND);              \
      return id;                                                              \
    }                                                                         \
                                                                              \
    PERFETTO_TP_ALL_COLUMN(DEFN, PERFETTO_TP_TABLE_COL_ACCESSOR)              \
                                                                              \
   private:                                                                   \
    enum class ColumnIndex : uint32_t {                                       \
      id,                                                                     \
      PERFETTO_TP_ALL_COLUMN(DEFN, PERFETTO_TP_NAME_COMMA) kNumCols           \
    };                                                                        \
                                                                              \
    PERFETTO_TP_TABLE_COLUMN(DEFN, PERFETTO_TP_TABLE_MEMBER)                  \
  }

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_MACROS_INTERNAL_H_
