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
                                      Range in) const {
  PERFETTO_CHECK(in.size() <= range_.size());
  PERFETTO_TP_TRACE(metatrace::Category::DB, "RangeOverlay::Search");

  auto in_in_inner = in.MoveRight(range_.start);
  auto inner_res = inner_->Search(op, sql_val, in_in_inner);
  if (inner_res.IsRange()) {
    return RangeOrBitVector(
        std::move(inner_res).TakeIfRange().MoveLeft(range_.start));
  }

  // For BitVector result we just have to move all of the values left by the
  // |range_.start|.
  BitVector inner_bv = std::move(inner_res).TakeIfBitVector();
  BitVector::Builder builder(in.end);
  uint32_t front_elements = builder.BitsUntilWordBoundaryOrFull();
  uint32_t ind_in_bv = in_in_inner.start;
  for (uint32_t i = 0; i < front_elements; ++i, ++ind_in_bv) {
    builder.Append(inner_bv.IsSet(ind_in_bv));
  }

  // Fast path: we compare as many groups of 64 elements as we can.
  // This should be very easy for the compiler to auto-vectorize.
  uint32_t fast_path_elements = builder.BitsInCompleteWordsUntilFull();
  for (uint32_t i = 0; i < fast_path_elements; i += BitVector::kBitsInWord) {
    uint64_t word = 0;
    // This part should be optimised by SIMD and is expected to be fast.
    for (uint32_t k = 0; k < BitVector::kBitsInWord; ++k, ++ind_in_bv) {
      bool comp_result = inner_bv.IsSet(ind_in_bv);
      word |= static_cast<uint64_t>(comp_result) << k;
    }
    builder.AppendWord(word);
  }

  // Slow path: we compare <64 elements and append to fill the Builder.
  uint32_t back_elements = builder.BitsUntilFull();
  for (uint32_t i = 0; i < back_elements; ++i, ++ind_in_bv) {
    builder.Append(inner_bv.IsSet(ind_in_bv));
  }
  return RangeOrBitVector(std::move(builder).Build());
}

RangeOrBitVector RangeOverlay::IndexSearch(FilterOp op,
                                           SqlValue sql_val,
                                           Indices indices) const {
  PERFETTO_TP_TRACE(metatrace::Category::DB, "RangeOverlay::IndexSearch");

  IndexVector storage_iv(indices.size);
  // Should be SIMD optimized.
  for (uint32_t i = 0; i < indices.size; ++i) {
    storage_iv[i] = indices.data[i] + range_.start;
  }
  return inner_->IndexSearch(
      op, sql_val,
      Indices{storage_iv.data(), static_cast<uint32_t>(storage_iv.size()),
              indices.state});
}

Range RangeOverlay::OrderedIndexSearch(FilterOp op,
                                       SqlValue sql_val,
                                       Indices indices) const {
  PERFETTO_TP_TRACE(metatrace::Category::DB,
                    "RangeOverlay::OrderedIndexSearch");
  IndexVector storage_iv(indices.size);
  // Should be SIMD optimized.
  for (uint32_t i = 0; i < indices.size; ++i) {
    storage_iv[i] = indices.data[i] + range_.start;
  }
  // We can safely run OrderedIndexSearch again, as moving indices to the right
  // doesn't remove the ordering.
  return inner_->OrderedIndexSearch(
      op, sql_val,
      Indices{storage_iv.data(), static_cast<uint32_t>(storage_iv.size()),
              indices.state});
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
