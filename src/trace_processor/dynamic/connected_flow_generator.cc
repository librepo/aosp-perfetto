/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "src/trace_processor/dynamic/connected_flow_generator.h"

#include <memory>
#include <queue>
#include <set>

#include "src/trace_processor/importers/common/flow_tracker.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

ConnectedFlowGenerator::ConnectedFlowGenerator(Mode mode,
                                               TraceProcessorContext* context)
    : mode_(mode), context_(context) {}

ConnectedFlowGenerator::~ConnectedFlowGenerator() = default;

util::Status ConnectedFlowGenerator::ValidateConstraints(
    const QueryConstraints& qc) {
  const auto& cs = qc.constraints();

  auto flow_id_fn = [this](const QueryConstraints::Constraint& c) {
    return c.column == static_cast<int>(
                           context_->storage->flow_table().GetColumnCount()) &&
           c.op == SQLITE_INDEX_CONSTRAINT_EQ;
  };
  bool has_flow_id_cs =
      std::find_if(cs.begin(), cs.end(), flow_id_fn) != cs.end();

  return has_flow_id_cs
             ? util::OkStatus()
             : util::ErrStatus("Failed to find required constraints");
}

namespace {

enum class FlowDirection {
  INCOMING,
  OUTGOING,
};

enum FlowVisitMode {
  INCOMING = 1 << 0,
  OUTGOING = 1 << 1,
  BOTH = INCOMING | OUTGOING,
};

enum RelativesVisitMode : uint8_t {
  NONE = 0,
  ANCESTORS = 1 << 0,
  DESCENDANTS = 1 << 1,
};

class BFS {
 public:
  BFS(TraceProcessorContext* context) : context_(context) {}

  RowMap GetResultingFlows() && { return RowMap(std::move(flow_rows_)); }

  BFS& Start(SliceId start_id) {
    slices_to_visit_.push({start_id, VisitType::START});
    known_slices_.insert(start_id);
    return *this;
  }

  void VisitAll(uint8_t visit_flow, RelativesVisitMode visit_relatives) {
    while (!slices_to_visit_.empty()) {
      SliceId slice_id = slices_to_visit_.front().first;
      VisitType visit_type = slices_to_visit_.front().second;
      slices_to_visit_.pop();

      // If the given slice is being visited due to being ancestor or descendant
      // of a previous one, do not compute ancestors or descendants again as the
      // result is going to be the same.
      if (visit_type != VisitType::VIA_RELATIVE) {
        GoToRelatives(slice_id, visit_relatives);
      }

      // If the slice was visited by a flow, do not try to go back.
      if ((visit_flow & INCOMING) &&
          visit_type != VisitType::VIA_OUTGOING_FLOW) {
        GoByFlow(slice_id, FlowDirection::INCOMING);
      }
      if ((visit_flow & OUTGOING) &&
          visit_type != VisitType::VIA_INCOMING_FLOW) {
        GoByFlow(slice_id, FlowDirection::OUTGOING);
      }
    }
  }

  BFS& GoToRelatives(SliceId slice_id, RelativesVisitMode visit_relatives) {
    if (visit_relatives & ANCESTORS)
      GoToRelativesImpl(Ancestors(slice_id).IterateRows());
    if (visit_relatives & DESCENDANTS)
      GoToRelativesImpl(Descendants(slice_id).IterateRows());
    return *this;
  }

 private:
  RowMap Ancestors(SliceId start_id) {
    const auto& slice = context_->storage->slice_table();
    auto start_row = slice.id().IndexOf(start_id);
    if (!start_row)
      return RowMap();

    std::vector<uint32_t> ids;

    auto maybe_parent_id = slice.parent_id()[*start_row];
    while (maybe_parent_id) {
      ids.push_back(maybe_parent_id.value().value);
      // Update the loop variable by looking up the next parent_id.
      maybe_parent_id =
          slice.parent_id()[*slice.id().IndexOf(*maybe_parent_id)];
    }
    return RowMap(ids);
  }

  RowMap Descendants(SliceId start_id) {
    const auto& slice = context_->storage->slice_table();
    auto start_row = slice.id().IndexOf(start_id);
    if (!start_row)
      return RowMap();

    // All nested descendents must be on the same track, with a ts between
    // |start_id.ts| and |start_id.ts| + |start_id.dur|, and who's depth is
    // larger then |start_row|'s. So we just use Filter to select all relevant
    // slices.
    return slice.FilterToRowMap(
        {slice.ts().ge(slice.ts()[*start_row]),
         slice.ts().le(slice.ts()[*start_row] + slice.dur()[*start_row]),
         slice.track_id().eq(slice.track_id()[*start_row].value),
         slice.depth().gt(slice.depth()[*start_row])});
  }

  enum class VisitType {
    START,
    VIA_INCOMING_FLOW,
    VIA_OUTGOING_FLOW,
    VIA_RELATIVE,
  };

  void GoByFlow(SliceId slice_id, FlowDirection flow_direction) {
    PERFETTO_DCHECK(known_slices_.count(slice_id) != 0);

    const auto& flow = context_->storage->flow_table();

    const TypedColumn<SliceId>& start_col =
        (flow_direction == FlowDirection::OUTGOING ? flow.slice_out()
                                                   : flow.slice_in());
    const TypedColumn<SliceId>& end_col =
        (flow_direction == FlowDirection::OUTGOING ? flow.slice_in()
                                                   : flow.slice_out());

    auto rows = flow.FilterToRowMap({start_col.eq(slice_id.value)});

    for (auto row_it = rows.IterateRows(); row_it; row_it.Next()) {
      flow_rows_.push_back(row_it.row());
      SliceId next_slice_id = end_col[row_it.row()];
      if (known_slices_.count(next_slice_id) != 0) {
        continue;
      }

      known_slices_.insert(next_slice_id);
      slices_to_visit_.push(
          {next_slice_id, flow_direction == FlowDirection::INCOMING
                              ? VisitType::VIA_INCOMING_FLOW
                              : VisitType::VIA_OUTGOING_FLOW});
    }

    return;
  }

  void GoToRelativesImpl(RowMap::Iterator it) {
    const auto& slice = context_->storage->slice_table();
    for (; it; it.Next()) {
      auto relative_slice_id = slice.id()[it.row()];
      if (known_slices_.count(relative_slice_id))
        continue;
      known_slices_.insert(relative_slice_id);
      slices_to_visit_.push({relative_slice_id, VisitType::VIA_RELATIVE});
    }
  }

  std::queue<std::pair<SliceId, VisitType>> slices_to_visit_;
  std::set<SliceId> known_slices_;
  std::vector<uint32_t> flow_rows_;

  TraceProcessorContext* context_;
};

}  // namespace

std::unique_ptr<Table> ConnectedFlowGenerator::ComputeTable(
    const std::vector<Constraint>& cs,
    const std::vector<Order>&) {
  const auto& flow = context_->storage->flow_table();
  const auto& slice = context_->storage->slice_table();

  auto it = std::find_if(cs.begin(), cs.end(), [&flow](const Constraint& c) {
    return c.col_idx == flow.GetColumnCount() && c.op == FilterOp::kEq;
  });

  PERFETTO_DCHECK(it != cs.end());

  SliceId start_id{static_cast<uint32_t>(it->value.AsLong())};

  if (!slice.id().IndexOf(start_id)) {
    PERFETTO_ELOG("Given slice id is invalid (ConnectedFlowGenerator)");
    return nullptr;
  }

  BFS bfs(context_);

  switch (mode_) {
    case Mode::CONNECTED_FLOW:
      bfs.Start(start_id).VisitAll(INCOMING | OUTGOING, NONE);
      break;
    case Mode::CONNECTED_TO_ANCESTOR_FLOW:
      bfs.Start(start_id)
          .GoToRelatives(start_id, ANCESTORS)
          .VisitAll(INCOMING | OUTGOING, NONE);
      break;
    case Mode::CONNECTED_TO_DESCENDANT_FLOW:
      bfs.Start(start_id)
          .GoToRelatives(start_id, DESCENDANTS)
          .VisitAll(INCOMING | OUTGOING, NONE);
      break;
    case Mode::FOLLOWING_FLOW:
      bfs.Start(start_id).VisitAll(OUTGOING, DESCENDANTS);
      break;
    case Mode::PRECEDING_FLOW:
      bfs.Start(start_id).VisitAll(INCOMING, ANCESTORS);
      break;
  }

  RowMap result_rows = std::move(bfs).GetResultingFlows();

  // Aditional column for start_id
  std::unique_ptr<NullableVector<uint32_t>> start_ids(
      new NullableVector<uint32_t>());

  for (size_t i = 0; i < result_rows.size(); i++) {
    start_ids->Append(start_id.value);
  }

  return std::unique_ptr<Table>(
      new Table(flow.Apply(RowMap(std::move(result_rows)))
                    .ExtendWithColumn("start_id", std::move(start_ids),
                                      TypedColumn<uint32_t>::default_flags() |
                                          TypedColumn<uint32_t>::kHidden)));
}

Table::Schema ConnectedFlowGenerator::CreateSchema() {
  auto schema = tables::FlowTable::Schema();
  schema.columns.push_back(Table::Schema::Column{
      "start_id", SqlValue::Type::kLong, /* is_id = */ false,
      /* is_sorted = */ false, /* is_hidden = */ true});
  return schema;
}

std::string ConnectedFlowGenerator::TableName() {
  switch (mode_) {
    case Mode::CONNECTED_FLOW:
      return "connected_flow";
    case Mode::CONNECTED_TO_ANCESTOR_FLOW:
      return "connected_to_ancestor_flow";
    case Mode::CONNECTED_TO_DESCENDANT_FLOW:
      return "connected_to_descendant_flow";
    case Mode::FOLLOWING_FLOW:
      return "following_flow";
    case Mode::PRECEDING_FLOW:
      return "preceding_flow";
  }
  PERFETTO_FATAL("Unexpected ConnectedFlowType");
}

uint32_t ConnectedFlowGenerator::EstimateRowCount() {
  return 1;
}
}  // namespace trace_processor
}  // namespace perfetto
