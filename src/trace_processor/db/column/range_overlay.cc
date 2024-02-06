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

#include "src/trace_processor/db/column/range_overlay.h"

#include "protos/perfetto/trace_processor/serialization.pbzero.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/db/column/types.h"
#include "src/trace_processor/tp_metatrace.h"

namespace perfetto {
namespace trace_processor {
namespace column {

using Range = Range;

RangeOverlay::RangeOverlay(std::unique_ptr<Column> inner, const Range range)
    : inner_(std::move(inner)), range_(range) {
  PERFETTO_CHECK(range_.end <= inner_->size());
}

SearchValidationResult RangeOverlay::ValidateSearchConstraints(
    SqlValue sql_val,
    FilterOp op) const {
  return inner_->ValidateSearchConstraints(sql_val, op);
}

RangeOrBitVector RangeOverlay::Search(FilterOp op,
                                      SqlValue sql_val,
                                      Range search_range) const {
  PERFETTO_CHECK(search_range.size() <= range_.size());
  PERFETTO_TP_TRACE(metatrace::Category::DB, "RangeOverlay::Search");

  Range inner_search_range = search_range.MoveRight(range_.start);
  auto inner_res = inner_->Search(op, sql_val, inner_search_range);
  if (inner_res.IsRange()) {
    return RangeOrBitVector(
        std::move(inner_res).TakeIfRange().MoveLeft(range_.start));
  }

  BitVector inner_res_bv = std::move(inner_res).TakeIfBitVector();
  PERFETTO_CHECK(inner_res_bv.size() == inner_search_range.end);
  PERFETTO_CHECK(inner_res_bv.CountSetBits(inner_search_range.start) == 0);

  BitVector bv = BitVector::Range(search_range.start, search_range.end,
                                  [&inner_res_bv, this](uint32_t i) {
                                    return inner_res_bv.IsSet(i + range_.start);
                                  });
  return RangeOrBitVector(std::move(bv));
}

RangeOrBitVector RangeOverlay::IndexSearch(FilterOp op,
                                           SqlValue sql_val,
                                           Indices indices) const {
  PERFETTO_TP_TRACE(metatrace::Category::DB, "RangeOverlay::IndexSearch");

  std::vector<uint32_t> storage_iv(indices.size);
  // Should be SIMD optimized.
  for (uint32_t i = 0; i < indices.size; ++i) {
    storage_iv[i] = indices.data[i] + range_.start;
  }
  return inner_->IndexSearch(
      op, sql_val, Indices{storage_iv.data(), indices.size, indices.state});
}

Range RangeOverlay::OrderedIndexSearch(FilterOp op,
                                       SqlValue sql_val,
                                       Indices indices) const {
  PERFETTO_TP_TRACE(metatrace::Category::DB, "RangeOverlay::IndexSearch");

  std::vector<uint32_t> storage_iv(indices.size);
  // Should be SIMD optimized.
  for (uint32_t i = 0; i < indices.size; ++i) {
    storage_iv[i] = indices.data[i] + range_.start;
  }
  return inner_->OrderedIndexSearch(
      op, sql_val, Indices{storage_iv.data(), indices.size, indices.state});
}

void RangeOverlay::StableSort(uint32_t*, uint32_t) const {
  // TODO(b/307482437): Implement.
  PERFETTO_FATAL("Not implemented");
}

void RangeOverlay::Sort(uint32_t*, uint32_t) const {
  // TODO(b/307482437): Implement.
  PERFETTO_FATAL("Not implemented");
}

void RangeOverlay::Serialize(StorageProto*) const {
  PERFETTO_FATAL("Not implemented");
}

}  // namespace column
}  // namespace trace_processor
}  // namespace perfetto
