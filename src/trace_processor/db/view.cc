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

#include "src/trace_processor/db/view.h"
#include <iterator>
#include <memory>
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/trace_processor/basic_types.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/db/typed_column.h"

namespace perfetto {
namespace trace_processor {

Table View::Query(const std::vector<Constraint>& cs,
                  const std::vector<Order>& ob,
                  const BitVector& cols_used) {
  /*
switch (type_) {
case View::Type::kTable:
// Base case.
return table_wrapper_.table->Filter(cs).Sort(ob);
case View::Type::kSelectRename: {
std::vector<Constraint> inner_cs;
for (const auto& c : cs) {
inner_cs.emplace_back(Constraint{
select_rename_wrapper_.OuterToInnerIdx(c.col_idx), c.op, c.value});
}

std::vector<Order> inner_obs;
for (const auto& o : ob) {
inner_obs.emplace_back(
Order{select_rename_wrapper_.OuterToInnerIdx(o.col_idx), o.desc});
}

uint32_t inner_cols = select_rename_wrapper_.inner->GetColumnCount();
BitVector inner_cols_used =
BitVector::Range(0, inner_cols, [this, &cols_used](uint32_t i) {
auto opt_idx = select_rename_wrapper_.InnerToOuterIdx(i);
return opt_idx ? cols_used.IsSet(*opt_idx) : false;
});
return select_rename_wrapper_.inner
->Query(inner_cs, inner_obs, std::move(inner_cols_used))
.SelectAndRenameColumns(select_rename_wrapper_.args);
}
case View::Type::kJoinOnceId: {
// Recursive cases.
std::vector<Constraint> left_cs;
std::vector<Constraint> right_cs;
uint32_t left_col_count = join_wrapper_.left->GetColumnCount();
uint32_t right_col_count = join_wrapper_.right->GetColumnCount();
for (const auto& c : cs) {
if (c.col_idx < left_col_count) {
left_cs.push_back(c);
} else {
Constraint modded = c;
modded.col_idx = c.col_idx - left_col_count;
right_cs.push_back(modded);
}
}

BitVector left_cols_used = BitVector::Range(
0, left_col_count,
[&cols_used](uint32_t i) { return cols_used.IsSet(i); });
BitVector right_cols_used = BitVector::Range(
0, right_col_count, [&cols_used, left_col_count](uint32_t i) {
return cols_used.IsSet(i + left_col_count);
});

if (right_cols_used.GetNumBitsSet() == 0) {
Table left_res =
join_wrapper_.left->Query(left_cs, {}, std::move(left_cols_used));
for (uint32_t i = 0; i < right_col_count; ++i) {
left_res.columns_.emplace_back(Column::DummyColumn(
join_wrapper_.right->schema().columns[i].name.c_str(), &left_res,
left_res.GetColumnCount()));
}
return left_res.Sort(ob);
}

const auto& left_cols = join_wrapper_.left->schema().columns;
{
auto it = std::find_if(left_cols.begin(), left_cols.end(),
             [this](const Table::Schema::Column& col) {
               return col.name == join_wrapper_.left_join_col;
             });
PERFETTO_CHECK(it != left_cols.end());
left_cols_used.Set(
static_cast<uint32_t>(std::distance(left_cols.begin(), it)));
}

Table left_res =
join_wrapper_.left->Query(left_cs, {}, std::move(left_cols_used));
const Column* left_col =
left_res.GetColumnByName(join_wrapper_.left_join_col);
PERFETTO_CHECK(!left_col->IsDummy());
PERFETTO_CHECK(!left_col->IsNullable());

Table right_res =
join_wrapper_.right->Query(right_cs, {}, std::move(right_cols_used));
const Column* right_col =
right_res.GetColumnByName(join_wrapper_.right_join_col);
const IdColumn<BaseId>& right_typed =
*IdColumn<BaseId>::FromColumn(right_col);

RowMap left_idx_rm;
std::vector<uint32_t> right_idx_vector;
const auto& left_typed = *TypedColumn<BaseId>::FromColumn(left_col);
if (right_res.row_count() > 0) {
for (auto it = left_typed.row_map().IterateRows(); it; it.Next()) {
base::Optional<uint32_t> opt_idx =
right_typed.IndexOf(left_typed.GetAtIdx(it.index()));
if (!opt_idx)
continue;

left_idx_rm.Insert(it.row());
right_idx_vector.emplace_back(*opt_idx);
}
}
return left_res.Apply(std::move(left_idx_rm))
.ExtendWithTable(right_res.Apply(RowMap(std::move(right_idx_vector))))
.Sort(ob);
}
}*/
  return {};
}

uint32_t View::GetColumnCount() {
  /*
  switch (type_) {
    case View::Type::kTable:
      return table_wrapper_.table->GetColumnCount();
    case View::Type::kSelectRename:
      return static_cast<uint32_t>(select_rename_wrapper_.args.size());
    case View::Type::kJoinOnceId:
      return join_wrapper_.left->GetColumnCount() +
             join_wrapper_.right->GetColumnCount();
  }
  */
  return 0;
}

uint32_t View::EstimateRowCount() {
  /*
  switch (type_) {
    case View::Type::kTable:
      return table_wrapper_.table->row_count();
    case View::Type::kSelectRename:
      return select_rename_wrapper_.inner->EstimateRowCount();
    case View::Type::kJoinOnceId:
      return std::max(join_wrapper_.left->EstimateRowCount(),
                      join_wrapper_.right->EstimateRowCount());
  }
  */
  return 0;
}

}  // namespace trace_processor
}  // namespace perfetto
