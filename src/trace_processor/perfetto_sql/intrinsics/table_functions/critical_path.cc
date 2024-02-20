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

#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/critical_path.h"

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
CriticalPathTable::~CriticalPathTable() = default;
}  // namespace tables

namespace {

  struct Node {
    uint32_t parent_id;
    uint32_t prev_id;
    int64_t ts;
    bool is_kernel;
  };

void CriticalPathImpl(tables::CriticalPathTable* table,
                      protos::pbzero::RepeatedBuilderResult::Decoder& ids,
                      protos::pbzero::RepeatedBuilderResult::Decoder& parent_ids,
                      protos::pbzero::RepeatedBuilderResult::Decoder& prev_ids,
                      protos::pbzero::RepeatedBuilderResult::Decoder& ts,
                      protos::pbzero::RepeatedBuilderResult::Decoder& is_kernels,
                      uint32_t start_id,
                      int64_t dur) {

    std::unordered_map<uint32_t, Node> graph;
    bool parse_error = false;
    auto node_ids = ids.int_values(&parse_error);
    auto parent_node_ids = parent_ids.int_values(&parse_error);
    auto prev_node_ids = prev_ids.int_values(&parse_error);
    auto node_ts = ts.int_values(&parse_error);
    auto node_is_kernels = is_kernels.int_values(&parse_error);
    for (; node_ids && parent_node_ids && prev_node_ids && node_ts && node_is_kernels;
         ++node_ids, ++parent_node_ids, ++prev_node_ids, ++node_ts, ++node_is_kernels) {
        uint32_t id = static_cast<uint32_t>(*node_ids);
        Node node {static_cast<uint32_t>(*parent_node_ids), static_cast<uint32_t>(*prev_node_ids), static_cast<int64_t>(*node_ts), static_cast<bool>(*node_is_kernels)};

        graph.insert({id, node});
  }
  if (parse_error) {
      //return base::ErrStatus("Failed while parsing nodes");
  }

  auto start_node = graph.find(start_id);
  std::vector<uint32_t> roots;

  if (start_node == graph.end()) {
      return;
  }

  int64_t current_ts = start_node->second.ts;
  while (current_ts > start_node->second.ts - dur) {
      auto node = graph.find(start_id);
      current_ts = node->second.ts;
      if (node != graph.end()) {
          roots.push_back(node->first);
      } else {
          break;
      }

      uint32_t prev_start_id = start_id;
      start_id = node->second.prev_id;
      if ((node->first != start_node->first && start_id == prev_start_id)) {
          break;
      }
  }

  std::vector<std::pair<uint32_t, int64_t>> result;

  std::vector<std::pair<uint32_t, int64_t>> kernel_roots;
  for (uint32_t root_start_id: roots) {
      auto root_start_node = graph.find(root_start_id);
      auto root_prev_node = graph.find(root_start_node->second.prev_id);
      if (root_prev_node == graph.end() || root_prev_node->first == root_start_node->first) {
          continue;
      }
      int64_t root_dur = root_start_node->second.ts - root_prev_node->second.ts;
      PERFETTO_LOG("root start id: %" PRIu32 ". dur: %" PRId64, graph.find(root_start_id)->first, root_dur);
      while (true) {
          auto node = graph.find(root_start_id);
          if (node != graph.end()) {
              result.push_back(std::make_pair(root_start_id, node->second.ts));
              if ((node->second.ts < std::max(root_start_node->second.ts - root_dur, start_node->second.ts - dur))) {
                  break;
              }
          } else {
              break;
          }

          uint32_t prev_root_start_id = root_start_id;
          root_start_id = node->second.is_kernel ? node->second.prev_id : node->second.parent_id;

          if (node->second.is_kernel && (node->second.prev_id != node->second.parent_id)) {
              auto prev_node = graph.find(root_start_id);
              auto cur_node = graph.find(prev_root_start_id);
              if (prev_node != graph.end() && cur_node != graph.end() && cur_node->first != prev_node->first) {
                  kernel_roots.push_back(std::make_pair(cur_node->first, std::min(std::min(cur_node->second.ts - prev_node->second.ts, root_dur), cur_node->second.ts - (start_node->second.ts + dur))));
                  PERFETTO_LOG("cur_node: %" PRIu32 ". dur: %" PRId64, cur_node->first, cur_node->second.ts - prev_node->second.ts);
              } else {
                  PERFETTO_LOG("Null cur or prev node");
              }
          }
          if ((node->first != root_start_node->first && root_start_id == prev_root_start_id)) {
              break;
          }
      }
  }

  for (auto root_it: kernel_roots) {
      auto root_start_node = graph.find(root_it.first);
      uint32_t root_start_id = root_start_node->first;
      //PERFETTO_LOG("root start id: %" PRIu32 ". dur: %" PRId64, graph.find(root_start_id)->first, root_dur);
      while (true) {
          auto node = graph.find(root_start_id);
          if (node != graph.end()) {
              PERFETTO_LOG("kernel_node: %" PRIu32, node->first);
              result.push_back(std::make_pair(node->first, node->second.ts));
              if ((node->second.ts < root_start_node->second.ts - root_it.second)) {
                  PERFETTO_LOG("break kernel_node: %" PRIu32 ". dur: %" PRId64, node->first, root_start_node->second.ts - root_it.second);
                  break;
              }
          } else {
              break;
          }

          uint32_t prev_root_start_id = root_start_id;
          root_start_id = node->second.parent_id;

          if ((node->first != root_start_node->first && root_start_id == prev_root_start_id)) {
              PERFETTO_LOG("final break kernel_node: %" PRIu32, node->first);
              break;
          }
      }
  }

  for (auto &res: result) {
      tables::CriticalPathTable::Row row;
      row.node_id = res.first;
      row.node_ts = res.second;
      table->Insert(row);
  }


  // std::vector<StackState> stack{{start_id, std::nullopt}};
  // while (!stack.empty()) {
  //   StackState stack_state = stack.back();
  //   stack.pop_back();

  //   if (seen_node_ids[stack_state.id]) {
  //     continue;
  //   }
  //   seen_node_ids[stack_state.id] = true;

  //   tables::CriticalPathTable::Row row;
  //   row.node_id = stack_state.id;
  //   row.parent_node_id = stack_state.parent_id;
  //   table->Insert(row);

  //   PERFETTO_DCHECK(stack_state.id < source_to_destinations_map.size());
  //   const auto& children = source_to_destinations_map[stack_state.id];
  //   for (auto it = children.rbegin(); it != children.rend(); ++it) {
  //     stack.emplace_back(StackState{*it, stack_state.id});
  //   }
  // }
}

}  // namespace

CriticalPath::CriticalPath(StringPool* pool) : pool_(pool) {}
CriticalPath::~CriticalPath() = default;

Table::Schema CriticalPath::CreateSchema() {
  return tables::CriticalPathTable::ComputeStaticSchema();
}

std::string CriticalPath::TableName() {
  return tables::CriticalPathTable::Name();
}

uint32_t CriticalPath::EstimateRowCount() {
  // TODO(zezeozue): improve this estimate.
  return 1024;
}

base::StatusOr<std::unique_ptr<Table>> CriticalPath::ComputeTable(
    const std::vector<SqlValue>& arguments) {
  PERFETTO_CHECK(arguments.size() == 7);

  const SqlValue& raw_parent_ids = arguments[0];
  const SqlValue& raw_prev_ids = arguments[1];
  const SqlValue& raw_ids = arguments[2];
  const SqlValue& raw_ts = arguments[3];
  const SqlValue& raw_is_kernels = arguments[4];
  const SqlValue& raw_start_node = arguments[5];
  const SqlValue& raw_dur = arguments[6];

  if (raw_parent_ids.type != SqlValue::kBytes) {
    return base::ErrStatus("critical_path: parent_node_ids should be a repeated field");
  }
  if (raw_prev_ids.type != SqlValue::kBytes) {
      return base::ErrStatus("critical_path: prev_node_ids should be a repeated field");
  }
  if (raw_ids.type != SqlValue::kBytes) {
      return base::ErrStatus("critical_path: node_ids should be a repeated field");
  }
  if (raw_ts.type != SqlValue::kBytes) {
    return base::ErrStatus("critical_path: node_ts should be a repeated field");
  }
  if (raw_is_kernels.type != SqlValue::kBytes) {
      return base::ErrStatus("critical_path: node_is_kernel should be a repeated field");
  }
  if (raw_start_node.type != SqlValue::kLong) {
    return base::ErrStatus("critical_path: start_node_id should be an integer");
  }
  if (raw_dur.type != SqlValue::kLong) {
    return base::ErrStatus("critical_path: dur should be an integer");
  }

  protos::pbzero::ProtoBuilderResult::Decoder proto_parent_ids(
      static_cast<const uint8_t*>(raw_parent_ids.AsBytes()),
      raw_parent_ids.bytes_count);
  if (!proto_parent_ids.is_repeated()) {
    return base::ErrStatus(
        "critical_path: parent_node_ids is not generated by RepeatedField function");
  }
  protos::pbzero::RepeatedBuilderResult::Decoder parent_ids(
      proto_parent_ids.repeated());

  protos::pbzero::ProtoBuilderResult::Decoder proto_prev_ids(
      static_cast<const uint8_t*>(raw_prev_ids.AsBytes()),
      raw_prev_ids.bytes_count);
  if (!proto_prev_ids.is_repeated()) {
    return base::ErrStatus(
        "critical_path: prev_node_ids is not generated by RepeatedField function");
  }
  protos::pbzero::RepeatedBuilderResult::Decoder prev_ids(
      proto_prev_ids.repeated());

  protos::pbzero::ProtoBuilderResult::Decoder proto_ids(
      static_cast<const uint8_t*>(raw_ids.AsBytes()),
      raw_ids.bytes_count);
  if (!proto_ids.is_repeated()) {
    return base::ErrStatus(
        "critical_path: node_ids is not generated by RepeatedField function");
  }
  protos::pbzero::RepeatedBuilderResult::Decoder ids(
      proto_ids.repeated());

  protos::pbzero::ProtoBuilderResult::Decoder proto_ts(
      static_cast<const uint8_t*>(raw_ts.AsBytes()),
      raw_ts.bytes_count);
  if (!proto_ts.is_repeated()) {
    return base::ErrStatus(
        "critical_path: node_ts is not generated by RepeatedField function");
  }
  protos::pbzero::RepeatedBuilderResult::Decoder ts(
      proto_ts.repeated());

  protos::pbzero::ProtoBuilderResult::Decoder proto_is_kernels(
      static_cast<const uint8_t*>(raw_is_kernels.AsBytes()),
      raw_is_kernels.bytes_count);
  if (!proto_is_kernels.is_repeated()) {
    return base::ErrStatus(
        "critical_path: node_is_kernels is not generated by RepeatedField function");
  }
  protos::pbzero::RepeatedBuilderResult::Decoder is_kernels(
      proto_is_kernels.repeated());

  uint32_t start_node_id = static_cast<uint32_t>(raw_start_node.AsLong());
  int64_t dur = static_cast<int64_t>(raw_dur.AsLong());

  auto table = std::make_unique<tables::CriticalPathTable>(pool_);
  CriticalPathImpl(table.get(), ids, parent_ids, prev_ids, ts, is_kernels, start_node_id, dur);
  return std::unique_ptr<Table>(std::move(table));
}

}  // namespace perfetto::trace_processor
