/*
 * Copyright (C) 2024 The Android Open Source Project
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

// using Key = std::string;
// using Value = std::any;
// using Row = std::tuple<Key, Value>;

// class FakeProto {
// public:
//   using FlatKey = std::string;

//   class Iterator {
//   public:
//     Iterator(const FakeProto& proto, int group_begin) : proto_{&proto},
//     group_begin_{group_begin}, group_end_{FindGroupEnd(proto, group_begin)} {
//     }

//     FakeProto operator*() const {
//       return FakeProto(*proto_->rows_, group_begin_, group_end_, /*TODO:
//       key_pos*/ -1);
//     }

//     Iterator& operator++() {
//       group_begin_ = group_end_;
//       group_end_ = FindGroupEnd(*proto_, group_begin_);
//       return *this;
//     }

//     explicit operator bool() const {
//       return group_begin_ != proto_->row_end_;
//     }

//   private:
//     int FindGroupEnd(const FakeProto& proto, int group_begin) const {
//       //TODO: implement
//       return -1;
//     }

//     const FakeProto* proto_;
//     int group_begin_;
//     int group_end_;
//   };

//   FakeProto(const std::vector<Row>& sorted_rows, int row_begin, int row_end,
//   int key_pos) : rows_{&sorted_rows}, row_begin_{row_begin},
//   row_end_{row_end}, key_pos_{key_pos} {}

//   Iterator IterateFields() const {
//     return Iterator{*this, row_begin_};
//   }

// private:
//   const std::vector<Row>* rows_;
//   int row_begin_;
//   int row_end_;
//   int key_pos_;
// };

// void addDefaultArgs(const FakeProto& message, const Descriptor& descriptor) {
//   auto existingFields = std::unordered_set<std::string>{};

//   for (auto it = message.IterateFields(); it; ++it) {
//     auto field = *it;
//     existingFields.insert(field.Name());

//     addDefaultArgs(field, descriptor.GetChildDescriptor(field.Name()));
//   }

//   for (auto it = descriptor.IterateField(); it; ++it) {
//     auto descriptor_field = *it;

//     bool field_exists = existingFields.find(descriptor_field.Name()) !=
//     existingFields.cend(); if (field_exists) {
//       continue;
//     }

//     defaultArgsTable.Add(message.KeyPrefix() + "." + descriptor_field.Name(),
//     GetDefaultValue(descriptor_field));
//   }
// }

#ifndef SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_TABLE_FUNCTIONS_DEFAULT_ARGS_H_
#define SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_TABLE_FUNCTIONS_DEFAULT_ARGS_H_

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "perfetto/ext/base/status_or.h"
#include "perfetto/trace_processor/basic_types.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_engine.h"
#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/static_table_function.h"

namespace perfetto::trace_processor {

class DefaultArgs : public StaticTableFunction {
 public:
  explicit DefaultArgs(StringPool*, PerfettoSqlEngine*);

  Table::Schema CreateSchema() override;
  std::string TableName() override;
  uint32_t EstimateRowCount() override;
  base::StatusOr<std::unique_ptr<Table>> ComputeTable(
      const std::vector<SqlValue>& arguments) override;

 private:
  StringPool* string_pool_ = nullptr;
  PerfettoSqlEngine* engine_ = nullptr;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_TABLE_FUNCTIONS_DEFAULT_ARGS_H_
