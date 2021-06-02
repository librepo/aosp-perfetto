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

#include "src/trace_processor/dynamic/experimental_flat_slice_generator.h"

#include <memory>
#include <set>

#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

ExperimentalFlatSliceGenerator::ExperimentalFlatSliceGenerator(
    TraceProcessorContext* context)
    : context_(context) {}

util::Status ExperimentalFlatSliceGenerator::ValidateConstraints(
    const QueryConstraints&) {
  return util::OkStatus();
}

std::unique_ptr<Table> ExperimentalFlatSliceGenerator::ComputeTable(
    const std::vector<Constraint>& cs,
    const std::vector<Order>&) {
  uint32_t source_id_col = context_->storage->slice_table().row_count();
  uint32_t start_ts_col = source_id_col + 1;
  uint32_t end_ts_col = start_ts_col + 1;

  auto start_it =
      std::find_if(cs.begin(), cs.end(), [start_ts_col](const Constraint& c) {
        return c.col_idx == start_ts_col && c.op == FilterOp::kEq;
      });
  auto end_it =
      std::find_if(cs.begin(), cs.end(), [end_ts_col](const Constraint& c) {
        return c.col_idx == end_ts_col && c.op == FilterOp::kEq;
      });

  auto bounds = context_->storage->GetTraceTimestampBoundsNs();
  int64_t start_bound =
      start_it == cs.end() ? bounds.first : start_it->value.AsLong();
  int64_t end_bound =
      end_it == cs.end() ? bounds.second : end_it->value.AsLong();

  const auto& slice = context_->storage->slice_table();

  std::unique_ptr<tables::ExperimentalFlatSliceTable> out(
      new tables::ExperimentalFlatSliceTable(
          context_->storage->mutable_string_pool(), nullptr));

  struct ActiveSlice {
    base::Optional<uint32_t> source_row;
    uint32_t out_row = std::numeric_limits<uint32_t>::max();

    bool is_sentinel() const { return !source_row; }
  };
  struct Track {
    std::vector<uint32_t> parents;
    ActiveSlice active;
    bool initialized = false;
  };
  std::unordered_map<TrackId, Track> tracks;

  auto insert_slice = [&](uint32_t i, int64_t ts,
                          tables::TrackTable::Id track_id) {
    tables::ExperimentalFlatSliceTable::Row row;
    row.ts = ts;
    row.dur = -1;
    row.track_id = track_id;
    row.category = slice.category()[i];
    row.name = slice.name()[i];
    row.arg_set_id = slice.arg_set_id()[i];
    row.source_id = slice.id()[i];
    row.start_bound = start_bound;
    row.end_bound = end_bound;
    return out->Insert(row).row;
  };
  auto insert_sentinel = [&](int64_t ts, TrackId track_id) {
    tables::ExperimentalFlatSliceTable::Row row;
    row.ts = ts;
    row.dur = -1;
    row.track_id = track_id;
    row.category = kNullStringId;
    row.name = kNullStringId;
    row.arg_set_id = kInvalidArgSetId;
    row.source_id = base::nullopt;
    row.start_bound = start_bound;
    row.end_bound = end_bound;
    return out->Insert(row).row;
  };

  auto terminate_active_slice = [&](uint32_t out_row, int64_t end_ts) {
    PERFETTO_DCHECK(out->dur()[out_row] == -1);
    int64_t out_ts = out->ts()[out_row];
    out->mutable_dur()->Set(out_row, end_ts - out_ts);
  };

  auto maybe_terminate_active_slice =
      [&](const Track& t, int64_t fin_ts) -> base::Optional<int64_t> {
    int64_t ts = slice.ts()[t.active.source_row.value()];
    int64_t dur = slice.dur()[t.active.source_row.value()];
    if (ts + dur > fin_ts)
      return base::nullopt;

    terminate_active_slice(t.active.out_row, ts + dur);
    return base::make_optional(ts + dur);
  };

  // Post-condition: |tracks[track_id].active| will always point to
  // a slice which finishes after |fin_ts| and has a |dur| == -1 in
  // |out|.
  auto output_slices_before = [&](TrackId track_id, int64_t fin_ts) {
    auto& t = tracks[track_id];

    // A sentinel slice cannot have parents.
    PERFETTO_DCHECK(!t.active.is_sentinel() || t.parents.empty());

    // If we have a sentinel slice active, we have nothing to output.
    if (t.active.is_sentinel())
      return;

    // First, handle the active slice by extending it to the end of the source.
    if (!maybe_terminate_active_slice(t, fin_ts)) {
      // This should really never happen with how this function is used in the
      // overall algortihm but return just in case.
      PERFETTO_DFATAL("Did not terminate active slice");
      return;
    }

    // Next, add any parents as appropriate.
    for (int64_t i = static_cast<int64_t>(t.parents.size()) - 1; i >= 0; --i) {
      uint32_t source_row = t.parents[static_cast<size_t>(i)];
      t.parents.pop_back();

      int64_t active_ts = out->ts()[t.active.out_row];
      int64_t active_dur = out->dur()[t.active.out_row];
      PERFETTO_DCHECK(active_dur != -1);

      t.active.source_row = source_row;
      t.active.out_row =
          insert_slice(source_row, active_ts + active_dur, track_id);

      if (slice.ts()[source_row] + slice.dur()[source_row] > fin_ts)
        break;
    }

    if (!t.parents.empty())
      return;

    // If the active slice is a sentinel, the check at the top of this function
    // should have caught it; all code only adds slices from source.
    PERFETTO_DCHECK(!t.active.is_sentinel());

    base::Optional<int64_t> active_end_ts =
        maybe_terminate_active_slice(t, fin_ts);
    if (active_end_ts) {
      // Add a sentinel slice after the end of the active slice.
      t.active.source_row = base::nullopt;
      t.active.out_row = insert_sentinel(active_end_ts.value(), track_id);
    }
  };

  for (uint32_t i = 0; i < slice.row_count(); ++i) {
    // TODO(lalitm): this can be optimized using a O(logn) lower bound/filter.
    // Not adding for now as a premature optimization but may be needed down the
    // line.
    int64_t ts = slice.ts()[i];
    if (ts < start_bound)
      continue;

    if (ts >= end_bound)
      break;

    TrackId track_id = slice.track_id()[i];
    Track& track = tracks[track_id];

    // Initalize the track (if needed) by adding a sentinel slice starting at
    // start_bound.
    if (!track.initialized) {
      track.active.out_row = insert_sentinel(start_bound, track_id);
      track.initialized = true;
    }
    output_slices_before(track_id, ts);
    terminate_active_slice(track.active.out_row, ts);

    // We should have sentinel slices iff the slice is a root.
    bool is_root = slice.depth()[i] == 0;
    PERFETTO_DCHECK(track.active.is_sentinel() == is_root);

    // The depth of our slice should also match the depth of the parent stack.
    PERFETTO_DCHECK(track.parents.size() == slice.depth()[i]);

    // If our current slice has a parent, that must be the active
    if (!is_root) {
      track.parents.push_back(*track.active.source_row);
    }

    track.active.source_row = i;
    track.active.out_row = insert_slice(i, ts, track_id);
  }
  return std::move(out);
}

Table::Schema ExperimentalFlatSliceGenerator::CreateSchema() {
  return tables::ExperimentalFlatSliceTable::Schema();
}

std::string ExperimentalFlatSliceGenerator::TableName() {
  return "experimental_flat_slice";
}

uint32_t ExperimentalFlatSliceGenerator::EstimateRowCount() {
  return 1;
}

}  // namespace trace_processor
}  // namespace perfetto
