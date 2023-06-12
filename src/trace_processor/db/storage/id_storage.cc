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

#include "src/trace_processor/db/storage/id_storage.h"
#include "perfetto/base/logging.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/db/storage/types.h"

namespace perfetto {
namespace trace_processor {
namespace storage {

using Range = RowMap::Range;

uint32_t IdStorage::LowerBound(uint32_t val, RowMap::Range search_range) const {
  uint32_t end = std::min(size_, search_range.end);

  if (val > search_range.start & val < end)
    return std::max(val, search_range.start);

  return size_;
}

RowMap::Range IdStorage::BinarySearchIntrinsic(FilterOp op,
                                               SqlValue sql_val,
                                               Range range) const {
  if (op == FilterOp::kIsNotNull)
    return range;

  if (op == FilterOp::kIsNull || op == FilterOp::kGlob)
    return RowMap::Range();

  if (sql_val.is_null())
    return range;

  if (sql_val.AsLong() > std::numeric_limits<uint32_t>::max() ||
      sql_val.AsLong() < std::numeric_limits<uint32_t>::min())
    return range;

  uint32_t val = static_cast<uint32_t>(sql_val.AsLong());

  if (op == FilterOp::kIsNotNull)
    return range;

  if (op == FilterOp::kIsNull || op == FilterOp::kGlob)
    return RowMap::Range();

  switch (op) {
    case FilterOp::kEq:
      return RowMap::Range(LowerBound(val, range), UpperBound(val, range));
    case FilterOp::kLe:
      return RowMap::Range(std::max(0u, range.start), UpperBound(val, range));
    case FilterOp::kLt:
      return RowMap::Range(std::max(0u, range.start), LowerBound(val, range));
    case FilterOp::kGe:
      return RowMap::Range(LowerBound(val, range), std::min(size_, range.end));
    case FilterOp::kGt:
      return RowMap::Range(UpperBound(val, range), std::min(size_, range.end));
    case FilterOp::kNe:
    case FilterOp::kIsNull:
    case FilterOp::kIsNotNull:
    case FilterOp::kGlob:
      return RowMap::Range();
  }
  return RowMap::Range();
}

void IdStorage::StableSort(uint32_t* indices, uint32_t indices_size) const {
  Sort(indices, indices_size);
}

void IdStorage::Sort(uint32_t* indices, uint32_t indices_size) const {
  std::sort(indices, indices + indices_size);
}

}  // namespace storage
}  // namespace trace_processor
}  // namespace perfetto
