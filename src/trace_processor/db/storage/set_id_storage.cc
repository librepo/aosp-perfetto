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

#include "src/trace_processor/db/storage/set_id_storage.h"

#include <functional>

#include "perfetto/base/logging.h"
#include "protos/perfetto/trace_processor/serialization.pbzero.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/db/storage/types.h"
#include "src/trace_processor/db/storage/utils.h"
#include "src/trace_processor/tp_metatrace.h"

namespace perfetto {
namespace trace_processor {
namespace storage {

namespace {

using Range = RowMap::Range;
using SetId = SetIdStorage::SetId;

uint32_t UpperBoundIntrinsic(const SetId* data, SetId id, RowMap::Range range) {
  if (id >= range.end) {
    return range.end;
  }
  auto upper =
      std::upper_bound(data + std::max(range.start, id), data + range.end, id);
  return static_cast<uint32_t>(std::distance(data, upper));
}

uint32_t LowerBoundIntrinsic(const SetId* data, SetId id, RowMap::Range range) {
  if (data[range.start] == id) {
    return range.start;
  }
  if (range.Contains(id) && data[id] == id) {
    return id;
  }
  // If none of the above are true, than |id| is not present in data, so we need
  // to look for the first value higher than |id|.
  return UpperBoundIntrinsic(data, id, range);
}

enum class SearchValidationResult { kOk = 0, kAllData = 1, kNoData = 2 };

SearchValidationResult ValidateSearchConstraints(SqlValue val, FilterOp op) {
  // NULL checks.
  if (PERFETTO_UNLIKELY(val.is_null())) {
    if (op == FilterOp::kIsNotNull) {
      return SearchValidationResult::kAllData;
    }
    if (op == FilterOp::kIsNull) {
      return SearchValidationResult::kNoData;
    }
    PERFETTO_FATAL(
        "Invalid filter operation. NULL should only be compared with 'IS NULL' "
        "and 'IS NOT NULL'");
  }

  // FilterOp checks. Switch so that we get a warning if new FilterOp is not
  // handled.
  switch (op) {
    case FilterOp::kEq:
    case FilterOp::kNe:
    case FilterOp::kLt:
    case FilterOp::kLe:
    case FilterOp::kGt:
    case FilterOp::kGe:
      break;
    case FilterOp::kIsNull:
    case FilterOp::kIsNotNull:
    case FilterOp::kGlob:
    case FilterOp::kRegex:
      return SearchValidationResult::kNoData;
  }

  // Type checks.
  if (PERFETTO_UNLIKELY(
          !(val.type == SqlValue::kLong || val.type == SqlValue::kDouble))) {
    return SearchValidationResult::kNoData;
  }

  // Bounds of the value.
  double_t num_val = val.type == SqlValue::kLong
                         ? static_cast<double_t>(val.AsLong())
                         : val.AsDouble();

  if (PERFETTO_UNLIKELY(num_val > std::numeric_limits<uint32_t>::max())) {
    if (op == FilterOp::kLe || op == FilterOp::kLt || op == FilterOp::kNe) {
      return SearchValidationResult::kAllData;
    }
    return SearchValidationResult::kNoData;
  }
  if (PERFETTO_UNLIKELY(num_val < std::numeric_limits<uint32_t>::min())) {
    if (op == FilterOp::kGe || op == FilterOp::kGt || op == FilterOp::kNe) {
      return SearchValidationResult::kAllData;
    }
    return SearchValidationResult::kNoData;
  }

  return SearchValidationResult::kOk;
}

bool DoubleSqlValIsUint32_t(double_t val) {
  return std::equal_to<double_t>()(
      val, static_cast<double_t>(static_cast<uint32_t>(val)));
}

}  // namespace

RangeOrBitVector SetIdStorage::Search(FilterOp op,
                                      SqlValue sql_val,
                                      RowMap::Range search_range) const {
  PERFETTO_TP_TRACE(metatrace::Category::DB, "SetIdStorage::Search",
                    [&search_range, op](metatrace::Record* r) {
                      r->AddArg("Start", std::to_string(search_range.start));
                      r->AddArg("End", std::to_string(search_range.end));
                      r->AddArg("Op",
                                std::to_string(static_cast<uint32_t>(op)));
                    });

  PERFETTO_DCHECK(search_range.end <= size());

  // After this switch we assume the search is valid.
  switch (ValidateSearchConstraints(sql_val, op)) {
    case SearchValidationResult::kOk:
      break;
    case SearchValidationResult::kAllData:
      return RangeOrBitVector(Range(0, search_range.end));
    case SearchValidationResult::kNoData:
      return RangeOrBitVector(Range());
  }

  // It's a valid filter operation if |sql_val| is a double, although it
  // requires special logic.
  if (sql_val.type == SqlValue::kDouble) {
    if (DoubleSqlValIsUint32_t(sql_val.AsDouble())) {
      // If double is the same as uint32_t, we should just "cast" the |sql_val|
      // to be treated as long.
      sql_val.long_value = static_cast<int64_t>(sql_val.AsDouble());
      sql_val.type = SqlValue::kLong;
    } else {
      // Logic for when the value is a real double.
      switch (op) {
        case FilterOp::kEq:
          // We know no Id is a double, so we should return no data.
          return RangeOrBitVector(Range());
        case FilterOp::kNe:
          // We know no Id is a double, so we should return all the data.
          return RangeOrBitVector(Range(0, search_range.end));
        case FilterOp::kLt:
        case FilterOp::kLe:
          // kLt with double is the same as kLe of `floor(double)`.
          sql_val.long_value = static_cast<int64_t>(sql_val.AsDouble());
          sql_val.type = SqlValue::kLong;
          op = FilterOp::kLe;
          break;
        case FilterOp::kGt:
        case FilterOp::kGe:
          // kGt with double is the same as kGe of `ceil(double)`.
          sql_val.long_value = static_cast<int64_t>(sql_val.AsDouble() + 1);
          sql_val.type = SqlValue::kLong;
          op = FilterOp::kGe;
          break;
        case FilterOp::kIsNotNull:
        case FilterOp::kIsNull:
        case FilterOp::kGlob:
        case FilterOp::kRegex:
          PERFETTO_FATAL("Invalid filter operation");
      }
    }
  }

  uint32_t val = static_cast<uint32_t>(sql_val.AsLong());

  if (op == FilterOp::kNe) {
    // Not equal is a special operation on binary search, as it doesn't define a
    // range, and rather just `not` range returned with `equal` operation.
    RowMap::Range eq_range =
        BinarySearchIntrinsic(FilterOp::kEq, val, search_range);
    BitVector bv(eq_range.start, true);
    bv.Resize(eq_range.end);
    bv.Resize(std::min(search_range.end - 1, eq_range.end), true);
    return RangeOrBitVector(std::move(bv));
  }
  return RangeOrBitVector(BinarySearchIntrinsic(op, val, search_range));
}

RangeOrBitVector SetIdStorage::IndexSearch(FilterOp op,
                                           SqlValue sql_val,
                                           uint32_t* indices,
                                           uint32_t indices_size,
                                           bool) const {
  PERFETTO_TP_TRACE(metatrace::Category::DB, "SetIdStorage::IndexSearch",
                    [indices_size, op](metatrace::Record* r) {
                      r->AddArg("Count", std::to_string(indices_size));
                      r->AddArg("Op",
                                std::to_string(static_cast<uint32_t>(op)));
                    });

  // After this switch we assume the search is valid.
  switch (ValidateSearchConstraints(sql_val, op)) {
    case SearchValidationResult::kOk:
      break;
    case SearchValidationResult::kAllData:
      return RangeOrBitVector(BitVector(indices_size, true));
    case SearchValidationResult::kNoData:
      return RangeOrBitVector(BitVector(indices_size, false));
  }

  uint32_t val = static_cast<uint32_t>(sql_val.AsLong());

  BitVector::Builder builder(indices_size);

  // TODO(mayzner): Instead of utils::IndexSearchWithComparator, use the
  // property of SetId data - that for each index i, data[i] <= i.
  switch (op) {
    case FilterOp::kEq:
      utils::IndexSearchWithComparator(val, values_->data(), indices,
                                       std::equal_to<uint32_t>(), builder);
      break;
    case FilterOp::kNe:
      utils::IndexSearchWithComparator(val, values_->data(), indices,
                                       std::not_equal_to<uint32_t>(), builder);
      break;
    case FilterOp::kLe:
      utils::IndexSearchWithComparator(val, values_->data(), indices,
                                       std::less_equal<uint32_t>(), builder);
      break;
    case FilterOp::kLt:
      utils::IndexSearchWithComparator(val, values_->data(), indices,
                                       std::less<uint32_t>(), builder);
      break;
    case FilterOp::kGt:
      utils::IndexSearchWithComparator(val, values_->data(), indices,
                                       std::greater<uint32_t>(), builder);
      break;
    case FilterOp::kGe:
      utils::IndexSearchWithComparator(val, values_->data(), indices,
                                       std::greater_equal<uint32_t>(), builder);
      break;
    case FilterOp::kIsNotNull:
      return RangeOrBitVector(Range(0, indices_size));
    case FilterOp::kIsNull:
      return RangeOrBitVector(Range());
    case FilterOp::kGlob:
    case FilterOp::kRegex:
      PERFETTO_FATAL("Illegal argument");
  }
  return RangeOrBitVector(std::move(builder).Build());
}

Range SetIdStorage::BinarySearchIntrinsic(FilterOp op,
                                          SetId val,
                                          Range range) const {
  switch (op) {
    case FilterOp::kEq:
      return Range(LowerBoundIntrinsic(values_->data(), val, range),
                   UpperBoundIntrinsic(values_->data(), val, range));
    case FilterOp::kLe: {
      return Range(range.start,
                   UpperBoundIntrinsic(values_->data(), val, range));
    }
    case FilterOp::kLt:
      return Range(range.start,
                   LowerBoundIntrinsic(values_->data(), val, range));
    case FilterOp::kGe:
      return Range(LowerBoundIntrinsic(values_->data(), val, range), range.end);
    case FilterOp::kGt:
      return Range(UpperBoundIntrinsic(values_->data(), val, range), range.end);
    case FilterOp::kIsNotNull:
      return range;
    case FilterOp::kNe:
      PERFETTO_FATAL("Shouldn't be called");
    case FilterOp::kIsNull:
    case FilterOp::kGlob:
    case FilterOp::kRegex:
      return Range();
  }
  return Range();
}

void SetIdStorage::StableSort(uint32_t*, uint32_t) const {
  // TODO(b/307482437): Implement.
  PERFETTO_ELOG("Not implemented");
}

void SetIdStorage::Sort(uint32_t*, uint32_t) const {
  // TODO(b/307482437): Implement.
  PERFETTO_ELOG("Not implemented");
}

void SetIdStorage::Serialize(
    protos::pbzero::SerializedColumn::Storage* msg) const {
  auto* vec_msg = msg->set_set_id_storage();
  vec_msg->set_values(reinterpret_cast<const uint8_t*>(values_->data()),
                      sizeof(SetId) * size());
}

}  // namespace storage
}  // namespace trace_processor
}  // namespace perfetto
