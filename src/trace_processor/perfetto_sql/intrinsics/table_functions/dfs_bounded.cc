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

#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/dfs_bounded.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/trace_processor/basic_types.h"
#include "protos/perfetto/trace_processor/metrics_impl.pbzero.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/tables_py.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::trace_processor {
namespace tables {
DfsBoundedTable::~DfsBoundedTable() = default;
}  // namespace tables

namespace {
using Destinations = std::vector<uint32_t>;

base::StatusOr<std::vector<Destinations>> ParseSourceToDestionationsMap(
    protos::pbzero::RepeatedBuilderResult::Decoder& source,
    protos::pbzero::RepeatedBuilderResult::Decoder& dest) {
  std::vector<Destinations> source_to_destinations_map;
  bool parse_error = false;
  auto source_node_ids = source.int_values(&parse_error);
  auto dest_node_ids = dest.int_values(&parse_error);

  for (; source_node_ids && dest_node_ids; ++source_node_ids, ++dest_node_ids) {
    source_to_destinations_map.resize(
        std::max(source_to_destinations_map.size(),
                 std::max(static_cast<size_t>(*source_node_ids + 1),
                          static_cast<size_t>(*dest_node_ids + 1))));
    source_to_destinations_map[static_cast<uint32_t>(*source_node_ids)]
            .push_back(static_cast<uint32_t>(*dest_node_ids));
  }
  if (parse_error) {
    return base::ErrStatus("Failed while parsing source or dest ids");
  }
  if (static_cast<bool>(source_node_ids) != static_cast<bool>(dest_node_ids)) {
    return base::ErrStatus(
        "dfs_bounded: length of source and destination columns is not the same");
  }
  return source_to_destinations_map;
}

base::StatusOr<std::vector<uint32_t>> ParseRootStartToEndMap(
    protos::pbzero::RepeatedBuilderResult::Decoder& start,
    protos::pbzero::RepeatedBuilderResult::Decoder& end) {
  std::vector<uint32_t> start_to_end_map;
  bool parse_error = false;
  auto start_node_ids = start.int_values(&parse_error);
  auto end_node_ids = end.int_values(&parse_error);

  for (; start_node_ids && end_node_ids; ++start_node_ids, ++end_node_ids) {
    start_to_end_map.resize(
        std::max(start_to_end_map.size(), static_cast<size_t>(*start_node_ids + 1)));
    start_to_end_map[static_cast<uint32_t>(*start_node_ids)] =
        static_cast<uint32_t>(*end_node_ids);
  }
  if (parse_error) {
    return base::ErrStatus("Failed while parsing start or end ids");
  }
  if (static_cast<bool>(start_node_ids) != static_cast<bool>(end_node_ids)) {
    return base::ErrStatus(
        "dfs_bounded: length of start and end columns is not the same");
  }
  return start_to_end_map;
}

void DfsBoundedImpl(tables::DfsBoundedTable* table,
             const std::vector<Destinations>& source_to_destinations_map,
             const std::vector<uint32_t>& root_map) {
  struct StackState {
    uint32_t id;
    std::optional<uint32_t> parent_id;
  };

  std::vector<uint8_t> seen_node_ids;
  std::vector<StackState> stack;
  for (uint32_t root_id = 0; root_id < root_map.size(); ++root_id) {
    if (root_map[root_id] == 0) {
      continue;
    }

    stack.clear();
    stack.push_back({root_id, std::nullopt});
    seen_node_ids.clear();
    seen_node_ids.resize(source_to_destinations_map.size());

    while (!stack.empty()) {
      StackState stack_state = stack.back();
      stack.pop_back();

      if (seen_node_ids[stack_state.id]) {
        continue;
      }
      seen_node_ids[stack_state.id] = true;

      tables::DfsBoundedTable::Row row;
      row.root_node_id = root_id;
      row.node_id = stack_state.id;
      row.parent_node_id = stack_state.parent_id;
      table->Insert(row);

      PERFETTO_DCHECK(stack_state.id < source_to_destinations_map.size());
      if (stack_state.id <= root_map[root_id]) {
        continue;
      }

      const auto& children = source_to_destinations_map[stack_state.id];
      for (auto it = children.rbegin(); it != children.rend(); ++it) {
          stack.emplace_back(StackState{*it, stack_state.id});
        }
      }
    }
  }
}  // namespace

DfsBounded::DfsBounded(StringPool* pool) : pool_(pool) {}
DfsBounded::~DfsBounded() = default;

Table::Schema DfsBounded::CreateSchema() {
  return tables::DfsBoundedTable::ComputeStaticSchema();
}

std::string DfsBounded::TableName() {
  return tables::DfsBoundedTable::Name();
}

uint32_t DfsBounded::EstimateRowCount() {
  // TODO(lalitm): improve this estimate.
  return 1024;
}

base::StatusOr<std::unique_ptr<Table>> DfsBounded::ComputeTable(
    const std::vector<SqlValue>& arguments) {
  PERFETTO_CHECK(arguments.size() == 4);

  const SqlValue& raw_source_ids = arguments[0];
  const SqlValue& raw_dest_ids = arguments[1];
  const SqlValue& raw_root_start_ids = arguments[2];
  const SqlValue& raw_root_end_ids = arguments[3];

  if (raw_source_ids.is_null() && raw_dest_ids.is_null() && raw_root_start_ids.is_null() &&
      raw_root_end_ids.is_null()) {
    return std::unique_ptr<Table>(std::make_unique<tables::DfsBoundedTable>(pool_));
  }
  if (raw_source_ids.is_null() || raw_dest_ids.is_null() || raw_root_start_ids.is_null()
      || raw_root_end_ids.is_null()) {
    return base::ErrStatus(
        "dfs_bounded: either all arguments should be null or none should be");
  }
  if (raw_source_ids.type != SqlValue::kBytes) {
    return base::ErrStatus("dfs_bounded: source_node_ids should be a repeated field");
  }
  if (raw_dest_ids.type != SqlValue::kBytes) {
    return base::ErrStatus("dfs_bounded: dest_node_ids should be a repeated field");
  }
  if (raw_root_start_ids.type != SqlValue::kBytes) {
    return base::ErrStatus("dfs_bounded: root_start_ids should be a repeated field");
  }
  if (raw_root_end_ids.type != SqlValue::kBytes) {
    return base::ErrStatus("dfs_bounded: root_end_ids should be a repeated field");
  }

  protos::pbzero::ProtoBuilderResult::Decoder proto_source_ids(
      static_cast<const uint8_t*>(raw_source_ids.AsBytes()),
      raw_source_ids.bytes_count);
  if (!proto_source_ids.is_repeated()) {
    return base::ErrStatus(
        "dfs_bounded: source_node_ids is not generated by RepeatedField function");
  }
  protos::pbzero::RepeatedBuilderResult::Decoder source_ids(
      proto_source_ids.repeated());

  protos::pbzero::ProtoBuilderResult::Decoder proto_dest_ids(
      static_cast<const uint8_t*>(raw_dest_ids.AsBytes()),
      raw_dest_ids.bytes_count);
  if (!proto_dest_ids.is_repeated()) {
    return base::ErrStatus(
        "dfs_bounded: dest_node_ids is not generated by RepeatedField function");
  }
  protos::pbzero::RepeatedBuilderResult::Decoder dest_ids(
      proto_dest_ids.repeated());

  protos::pbzero::ProtoBuilderResult::Decoder proto_root_start_ids(
      static_cast<const uint8_t*>(raw_root_start_ids.AsBytes()),
      raw_root_start_ids.bytes_count);
  if (!proto_root_start_ids.is_repeated()) {
    return base::ErrStatus(
        "dfs_bounded: root_start_ids is not generated by RepeatedField function");
  }
  protos::pbzero::RepeatedBuilderResult::Decoder root_start_ids(
      proto_root_start_ids.repeated());

  protos::pbzero::ProtoBuilderResult::Decoder proto_root_end_ids(
      static_cast<const uint8_t*>(raw_root_end_ids.AsBytes()),
      raw_root_end_ids.bytes_count);
  if (!proto_root_end_ids.is_repeated()) {
    return base::ErrStatus(
        "dfs_bounded: root_end_ids is not generated by RepeatedField function");
  }
  protos::pbzero::RepeatedBuilderResult::Decoder root_end_ids(
      proto_root_end_ids.repeated());

  ASSIGN_OR_RETURN(auto map,
                   ParseSourceToDestionationsMap(source_ids, dest_ids));

  ASSIGN_OR_RETURN(auto roots,
                   ParseRootStartToEndMap(root_start_ids, root_end_ids));

  auto table = std::make_unique<tables::DfsBoundedTable>(pool_);
  DfsBoundedImpl(table.get(), map, roots);
  return std::unique_ptr<Table>(std::move(table));
}

}  // namespace perfetto::trace_processor
