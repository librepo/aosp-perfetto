/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/trace_processor/db/column/fake_storage.h"
#include <algorithm>
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/db/column/column.h"
#include "src/trace_processor/db/column/types.h"

namespace perfetto {
namespace trace_processor {
namespace column {

using Range = RowMap::Range;

FakeStorage::FakeStorage(uint32_t size, SearchStrategy strategy)
    : size_(size), strategy_(strategy) {}

SearchValidationResult FakeStorage::ValidateSearchConstraints(SqlValue,
                                                              FilterOp) const {
  return SearchValidationResult::kOk;
}

RangeOrBitVector FakeStorage::Search(FilterOp, SqlValue, Range in) const {
  switch (strategy_) {
    case kAll:
      return RangeOrBitVector(in);
    case kNone:
      return RangeOrBitVector(Range());
    case kRange:
      return RangeOrBitVector(Range(std::max(in.start, range_.start),
                                    std::min(in.end, range_.end)));
    case kIndexVector: {
      BitVector res = BitVector::Range(in.start, in.end, [this](uint32_t i) {
        return std::find(index_vector_.begin(), index_vector_.end(), i) !=
               index_vector_.end();
      });
      return RangeOrBitVector(std::move(res));
    }
    case kBitVector:
      return RangeOrBitVector{bit_vector_.IntersectRange(in.start, in.end)};
  }
  PERFETTO_FATAL("For GCC");
}

RangeOrBitVector FakeStorage::IndexSearch(FilterOp,
                                          SqlValue,
                                          Indices indices) const {
  switch (strategy_) {
    case kAll:
      return RangeOrBitVector(Range(0, indices.size));
    case kNone:
      return RangeOrBitVector(Range());
    case kRange:
    case kIndexVector:
    case kBitVector: {
      BitVector::Builder builder(indices.size);
      for (const uint32_t* it = indices.data; it != indices.data + indices.size;
           ++it) {
        bool in_range = strategy_ == kRange && range_.Contains(*it);
        bool in_iv = strategy_ == kIndexVector &&
                     std::find(index_vector_.begin(), index_vector_.end(),
                               *it) != index_vector_.end();
        bool in_bv = strategy_ == kBitVector && bit_vector_.IsSet(*it);
        builder.Append(in_range || in_iv || in_bv);
      }
      return RangeOrBitVector(std::move(builder).Build());
    }
  }
  PERFETTO_FATAL("For GCC");
}

Range FakeStorage::OrderedIndexSearch(FilterOp,
                                      SqlValue,
                                      Indices indices) const {
  if (strategy_ == kAll) {
    return Range(0, indices.size);
  }

  if (strategy_ == kNone) {
    return Range();
  }

  if (strategy_ == kRange) {
    // We are looking at intersection of |range_| and |indices_|.
    const uint32_t* first_in_range = std::partition_point(
        indices.data, indices.data + indices.size,
        [this](uint32_t i) { return !range_.Contains(i); });
    uint32_t start =
        static_cast<uint32_t>(std::distance(indices.data, first_in_range));
    const uint32_t* first_outside_range =
        std::partition_point(first_in_range, indices.data + indices.size,
                             [this](uint32_t i) { return range_.Contains(i); });
    uint32_t end =
        static_cast<uint32_t>(std::distance(indices.data, first_outside_range));
    return Range(start, end);
  }

  if (strategy_ == kIndexVector) {
    const uint32_t* first_in_iv = std::partition_point(
        indices.data, indices.data + indices.size, [this](uint32_t i) {
          return std::find(index_vector_.begin(), index_vector_.end(), i) ==
                 index_vector_.end();
        });
    uint32_t start =
        static_cast<uint32_t>(std::distance(indices.data, first_in_iv));
    const uint32_t* first_outside_iv = std::partition_point(
        first_in_iv, indices.data + indices.size, [this](uint32_t i) {
          return std::find(index_vector_.begin(), index_vector_.end(), i) !=
                 index_vector_.end();
        });
    uint32_t end =
        static_cast<uint32_t>(std::distance(indices.data, first_outside_iv));
    return Range(start, end);
  }

  PERFETTO_DCHECK(strategy_ == kBitVector);
  // We are looking at intersection of |range_| and |bit_vector_|.
  const uint32_t* first_set = std::partition_point(
      indices.data, indices.data + indices.size,
      [this](uint32_t i) { return !bit_vector_.IsSet(i); });
  uint32_t start =
      static_cast<uint32_t>(std::distance(indices.data, first_set));
  const uint32_t* first_non_set =
      std::partition_point(first_set, indices.data + indices.size,
                           [this](uint32_t i) { return bit_vector_.IsSet(i); });
  uint32_t end =
      static_cast<uint32_t>(std::distance(indices.data, first_non_set));
  return Range(start, end);
}

void FakeStorage::StableSort(uint32_t*, uint32_t) const {
  // TODO(b/307482437): Implement.
  PERFETTO_FATAL("Not implemented");
}

void FakeStorage::Sort(uint32_t*, uint32_t) const {
  // TODO(b/307482437): Implement.
  PERFETTO_FATAL("Not implemented");
}

void FakeStorage::Serialize(StorageProto*) const {
  // FakeStorage doesn't really make sense to serialize.
  PERFETTO_FATAL("Not implemented");
}

}  // namespace column
}  // namespace trace_processor
}  // namespace perfetto
