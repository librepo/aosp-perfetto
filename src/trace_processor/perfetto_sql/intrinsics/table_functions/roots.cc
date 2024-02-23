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

#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/roots.h"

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
RootsTable::~RootsTable() = default;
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
        "root: length of source and destination columns is not the same");
  }
  return source_to_destinations_map;
}

void RootsImpl(tables::RootsTable* table,
             const std::vector<Destinations>& source_to_destinations_map,
             std::vector<uint8_t>& seen_node_ids) {
  struct StackState {
    uint32_t id;
    std::optional<uint32_t> parent_id;
  };

    std::vector<uint32_t> roots;
    std::unordered_map<uint32_t, uint32_t> parent_map;
    std::vector<uint32_t> parents;
    for (uint32_t node_id = 0; node_id < source_to_destinations_map.size(); node_id++) {
        for (auto cit = source_to_destinations_map[node_id].begin(); cit != source_to_destinations_map[node_id].end(); ++cit) {
            if (node_id != *cit) {
                parent_map[*cit] = node_id;
                parents.push_back(node_id);
            }
        }
    }

    for (auto it = parents.begin(); it != parents.end(); it++) {
        auto parent = parent_map.find(*it);
        if (parent == parent_map.end()) {
            PERFETTO_LOG("roots: %" PRIu32, *it);
            roots.push_back(*it);
        }
    }

    for (auto it = roots.begin(); it != roots.end(); it++) {
        std::vector<uint32_t> stack{*it};

        while (!stack.empty()) {
            uint32_t id = stack.back();
            stack.pop_back();

            if (seen_node_ids[id]) {
                continue;
            }
            seen_node_ids[id] = true;

            tables::RootsTable::Row row;
            row.node_id = id;
            row.root_node_id = *it;
            table->Insert(row);

            const auto& children = source_to_destinations_map[id];
            for (auto cit = children.rbegin(); cit != children.rend(); ++cit) {
                stack.emplace_back(*cit);
            }
        }
    }
}

}  // namespace

Roots::Roots(StringPool* pool) : pool_(pool) {}
Roots::~Roots() = default;

Table::Schema Roots::CreateSchema() {
  return tables::RootsTable::ComputeStaticSchema();
}

std::string Roots::TableName() {
  return tables::RootsTable::Name();
}

uint32_t Roots::EstimateRowCount() {
  // TODO(zezeozue): improve this estimate.
  return 1024;
}

base::StatusOr<std::unique_ptr<Table>> Roots::ComputeTable(
    const std::vector<SqlValue>& arguments) {
  PERFETTO_CHECK(arguments.size() == 2);

  const SqlValue& raw_source_ids = arguments[0];
  const SqlValue& raw_dest_ids = arguments[1];

  if (raw_source_ids.type != SqlValue::kBytes) {
    return base::ErrStatus("root: source_node_ids should be a repeated field");
  }
  if (raw_dest_ids.type != SqlValue::kBytes) {
    return base::ErrStatus("root: dest_node_ids should be a repeated field");
  }

  protos::pbzero::ProtoBuilderResult::Decoder proto_source_ids(
      static_cast<const uint8_t*>(raw_source_ids.AsBytes()),
      raw_source_ids.bytes_count);
  if (!proto_source_ids.is_repeated()) {
    return base::ErrStatus(
        "root: source_node_ids is not generated by RepeatedField function");
  }
  protos::pbzero::RepeatedBuilderResult::Decoder source_ids(
      proto_source_ids.repeated());

  protos::pbzero::ProtoBuilderResult::Decoder proto_dest_ids(
      static_cast<const uint8_t*>(raw_dest_ids.AsBytes()),
      raw_dest_ids.bytes_count);
  if (!proto_dest_ids.is_repeated()) {
    return base::ErrStatus(
        "root: dest_node_ids is not generated by RepeatedField function");
  }
  protos::pbzero::RepeatedBuilderResult::Decoder dest_ids(
      proto_dest_ids.repeated());

    ASSIGN_OR_RETURN(auto map,
                     ParseSourceToDestionationsMap(source_ids, dest_ids));
  std::vector<uint8_t> seen_node_ids(map.size());
  auto table = std::make_unique<tables::RootsTable>(pool_);
  RootsImpl(table.get(), map, seen_node_ids);
  return std::unique_ptr<Table>(std::move(table));
}

}  // namespace perfetto::trace_processor
