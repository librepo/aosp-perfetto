/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/dominator_tree.h"

#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/trace_processor/basic_types.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/column/types.h"
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_engine.h"
#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/tables_py.h"
#include "src/trace_processor/sqlite/sql_source.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_processor {
// namespace {

// std::string ToVis(const Table& table) {
//   const ColumnLegacy* id_column = table.GetColumnByName("id");
//   const ColumnLegacy* type_column = table.GetColumnByName("type");
//   const ColumnLegacy* graph_id_column =
//   table.GetColumnByName("graph_table_id"); const ColumnLegacy*
//   graph_parent_id_column =
//       table.GetColumnByName("graph_table_parent_id");

//   std::vector<std::string> lines;
//   for (uint32_t i = 0; i < table.row_count(); ++i) {
//     int64_t id = id_column->Get(i).long_value;
//     const char* type = type_column->Get(i).AsString();
//     int64_t graph_id = graph_id_column->Get(i).long_value;
//     int64_t graph_parent_id = graph_parent_id_column->Get(i).long_value;
//     lines.push_back("" + std::to_string(id) + ", " + type + ", " +
//                     std::to_string(graph_id) + ", " +
//                     std::to_string(graph_parent_id));
//   }
//   std::string output;
//   output += "\n";
//   for (const std::string& line : lines) {
//     output += line;
//     output += "\n";
//   }
//   return output;
// }

// void ExpectOutput(const Table& table, const std::string& expected) {
//   const auto& actual = ToVis(table);
//   EXPECT_EQ(actual, expected)
//       << "Actual:" << actual << "\nExpected:" << expected;
// }

// std::string GraphTableSql(
//     const char* table_name,
//     const std::vector<std::pair<int64_t, int64_t>>& edges) {
//   std::string query =
//       std::string("CREATE PERFETTO TABLE ") + table_name + " AS";
//   for (auto it = begin(edges); it != end(edges); ++it) {
//     query += "  SELECT " + std::to_string(it->first) + " AS source_id, " +
//              std::to_string(it->second) + " AS dest_id";
//     if (it != std::prev(end(edges))) {
//       query += "  UNION";
//     } else {
//       query += ";";
//     }
//   }
//   return query;
// }

// TEST(DominatorTree, TwoNodes) {
//   StringPool pool;
//   PerfettoSqlEngine engine{&pool};
//   engine.Execute(SqlSource::FromExecuteQuery(GraphTableSql("foo", {{10,
//   11}}))); std::unique_ptr<Table> res; Constraint
//   c{tables::DominatorTreeTable::ColumnIndex::in_table_name,
//                FilterOp::kEq, SqlValue::String("foo")};
//   DominatorTree generator{&pool, engine};
//   base::Status status = generator.ComputeTable({c}, {}, BitVector(), res);
//   ASSERT_TRUE(status.ok()) << status.message();
//   ASSERT_EQ(res->row_count(), 2u);
//   ExpectOutput(*res, R"(
// 0, __dominator_tree, 10, 0
// 1, __dominator_tree, 11, 10
// )");
// }

// TEST(DominatorTree, LengauerTarjanExample) {
//   StringPool pool;
//   PerfettoSqlEngine engine{&pool};
//   engine.Execute(SqlSource::FromExecuteQuery(GraphTableSql(
//       "foo", {{1, int64_t('R')},  // 1 is the artifitial entry node
//               {int64_t('R'), int64_t('A')},
//               {int64_t('R'), int64_t('B')},
//               {int64_t('R'), int64_t('C')},
//               {int64_t('A'), int64_t('D')},
//               {int64_t('B'), int64_t('A')},
//               {int64_t('B'), int64_t('D')},
//               {int64_t('B'), int64_t('E')},
//               {int64_t('C'), int64_t('F')},
//               {int64_t('C'), int64_t('G')},
//               {int64_t('D'), int64_t('L')},
//               {int64_t('E'), int64_t('H')},
//               {int64_t('F'), int64_t('I')},
//               {int64_t('G'), int64_t('I')},
//               {int64_t('G'), int64_t('J')},
//               {int64_t('H'), int64_t('E')},
//               {int64_t('H'), int64_t('K')},
//               {int64_t('I'), int64_t('K')},
//               {int64_t('J'), int64_t('I')},
//               {int64_t('K'), int64_t('I')},
//               {int64_t('K'), int64_t('R')},
//               {int64_t('L'), int64_t('H')}})));
//   std::unique_ptr<Table> res;
//   Constraint c{tables::DominatorTreeTable::ColumnIndex::in_table_name,
//                FilterOp::kEq, SqlValue::String("foo")};
//   DominatorTree generator{&pool, engine};
//   base::Status status = generator.ComputeTable({c}, {}, BitVector(), res);
//   ASSERT_TRUE(status.ok()) << status.message();
//   ASSERT_EQ(res->row_count(), 14u);
//   ExpectOutput(*res, R"(
// 0, __dominator_tree, 1, 0
// 1, __dominator_tree, 65, 82
// 2, __dominator_tree, 66, 82
// 3, __dominator_tree, 67, 82
// 4, __dominator_tree, 68, 82
// 5, __dominator_tree, 69, 82
// 6, __dominator_tree, 70, 67
// 7, __dominator_tree, 71, 67
// 8, __dominator_tree, 72, 82
// 9, __dominator_tree, 73, 82
// 10, __dominator_tree, 74, 71
// 11, __dominator_tree, 75, 82
// 12, __dominator_tree, 76, 68
// 13, __dominator_tree, 82, 1
// )");
// }

// TEST(DominatorTree, SmallCompleteGraphWithEntry) {
//   StringPool pool;
//   PerfettoSqlEngine engine{&pool};
//   engine.Execute(SqlSource::FromExecuteQuery(
//       GraphTableSql("foo", {{1, 10},  // 1 is the artifitial entry node
//                             {10, 10},
//                             {10, 11},
//                             {10, 12},
//                             {11, 10},
//                             {11, 11},
//                             {11, 12},
//                             {12, 10},
//                             {12, 11},
//                             {12, 12}})));
//   std::unique_ptr<Table> res;
//   Constraint c{tables::DominatorTreeTable::ColumnIndex::in_table_name,
//                FilterOp::kEq, SqlValue::String("foo")};
//   DominatorTree generator{&pool, engine};
//   base::Status status = generator.ComputeTable({c}, {}, BitVector(), res);
//   ASSERT_TRUE(status.ok()) << status.message();
//   ASSERT_EQ(res->row_count(), 4u);
//   // Expect all idoms to be the entry point 10, except 10 itself
//   ExpectOutput(*res, R"(
// 0, __dominator_tree, 1, 0
// 1, __dominator_tree, 10, 1
// 2, __dominator_tree, 11, 10
// 3, __dominator_tree, 12, 10
// )");
// }

// TEST(DominatorTree, Forrest) {
//   StringPool pool;
//   PerfettoSqlEngine engine{&pool};
//   engine.Execute(SqlSource::FromExecuteQuery(GraphTableSql("foo", {{1, 2},
//                                                                    {1, 3},
//                                                                    {2, 4},
//                                                                    {2, 5},
//                                                                    {3, 6},
//                                                                    {3, 7},
//                                                                    {11, 12},
//                                                                    {11, 13},
//                                                                    {12, 14},
//                                                                    {12, 15},
//                                                                    {13, 16},
//                                                                    {21, 22},
//                                                                    {22,
//                                                                    24}})));
//   std::unique_ptr<Table> res;
//   Constraint c{tables::DominatorTreeTable::ColumnIndex::in_table_name,
//                FilterOp::kEq, SqlValue::String("foo")};
//   DominatorTree generator{&pool, engine};
//   base::Status status = generator.ComputeTable({c}, {}, BitVector(), res);
//   ASSERT_TRUE(status.ok()) << status.message();
//   ASSERT_EQ(res->row_count(), 16u);
//   // Expect a replica of the input
//   ExpectOutput(*res, R"(
// 0, __dominator_tree, 1, 0
// 1, __dominator_tree, 2, 1
// 2, __dominator_tree, 3, 1
// 3, __dominator_tree, 4, 2
// 4, __dominator_tree, 5, 2
// 5, __dominator_tree, 6, 3
// 6, __dominator_tree, 7, 3
// 7, __dominator_tree, 11, 0
// 8, __dominator_tree, 12, 11
// 9, __dominator_tree, 13, 11
// 10, __dominator_tree, 14, 12
// 11, __dominator_tree, 15, 12
// 12, __dominator_tree, 16, 13
// 13, __dominator_tree, 21, 0
// 14, __dominator_tree, 22, 21
// 15, __dominator_tree, 24, 22
// )");
// }

// TEST(DominatorTree, EmptyTable) {
//   StringPool pool;
//   PerfettoSqlEngine engine{&pool};
//   engine.Execute(SqlSource::FromExecuteQuery(
//       "CREATE PERFETTO TABLE bar AS"
//       "  SELECT 1 as source_id, 1 as dest_id;"
//       "CREATE PERFETTO TABLE foo AS"
//       "  SELECT * FROM bar WHERE source_id == 100;"));
//   std::unique_ptr<Table> res;
//   Constraint c{tables::DominatorTreeTable::ColumnIndex::in_table_name,
//                FilterOp::kEq, SqlValue::String("foo")};
//   DominatorTree generator{&pool, engine};
//   base::Status status = generator.ComputeTable({c}, {}, BitVector(), res);
//   ASSERT_TRUE(status.ok()) << status.message();
//   ASSERT_EQ(res->row_count(), 0u);
//   ExpectOutput(*res, R"(
// )");
// }

// TEST(DominatorTree, OneNode) {
//   StringPool pool;
//   PerfettoSqlEngine engine{&pool};
//   engine.Execute(SqlSource::FromExecuteQuery(GraphTableSql("foo", {{10,
//   10}}))); std::unique_ptr<Table> res; Constraint
//   c{tables::DominatorTreeTable::ColumnIndex::in_table_name,
//                FilterOp::kEq, SqlValue::String("foo")};
//   DominatorTree generator{&pool, engine};
//   base::Status status = generator.ComputeTable({c}, {}, BitVector(), res);
//   ASSERT_TRUE(status.ok()) << status.message();
//   ASSERT_EQ(res->row_count(), 1u);
//   ExpectOutput(*res, R"(
// 0, __dominator_tree, 10, 0
// )");
// }

// TEST(DominatorTree, NoEntryNode) {
//   StringPool pool;
//   PerfettoSqlEngine engine{&pool};
//   engine.Execute(
//       SqlSource::FromExecuteQuery(GraphTableSql("foo", {{10, 11}, {11,
//       10}})));
//   std::unique_ptr<Table> res;
//   Constraint c{tables::DominatorTreeTable::ColumnIndex::in_table_name,
//                FilterOp::kEq, SqlValue::String("foo")};
//   DominatorTree generator{&pool, engine};
//   base::Status status = generator.ComputeTable({c}, {}, BitVector(), res);
//   ASSERT_TRUE(status.ok()) << status.message();
//   ASSERT_EQ(res->row_count(), 0u);
//   ExpectOutput(*res, R"(
// )");
// }

// }  // namespace
}  // namespace perfetto::trace_processor
