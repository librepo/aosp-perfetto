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

#ifndef SRC_TRACE_PROCESSOR_TABLE_MACROS_H_
#define SRC_TRACE_PROCESSOR_TABLE_MACROS_H_

#include "src/trace_processor/table.h"

namespace perfetto {
namespace trace_processor {

#define PERFETTO_TP_TABLE_ENUM(name, ...) name,

#define PERFETTO_TP_TABLE_CONSTRUCTOR(name, ...) \
  columns_.emplace_back(#name, &name##_storage_, this);

#define PERFETTO_TP_TABLE_ADD_PARAMS(name, type, ...) type name,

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
    table_type() : Table() {                                                  \
      SCHEMA(PERFETTO_TP_TABLE_CONSTRUCTOR)                                   \
    }                                                                         \
                                                                              \
    uint32_t Add(SCHEMA(PERFETTO_TP_TABLE_ADD_PARAMS)                         \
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
  table_type* mutable_##table_name() { return &table_name##_; }               \
                                                                              \
 private:                                                                     \
  table_type table_name##_;
// clang-format on

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLE_MACROS_H_
