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

#include "src/trace_processor/db/storage/arrangement_storage.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "protos/perfetto/trace_processor/serialization.pbzero.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/tp_metatrace.h"

namespace perfetto {
namespace trace_processor {
namespace storage {
namespace {

using Range = RowMap::Range;

}  // namespace

ArrangementStorage::ArrangementStorage(std::unique_ptr<Storage> inner,
                                       const std::vector<uint32_t>* arrangement)
    : inner_(std::move(inner)), arrangement_(arrangement) {
  PERFETTO_DCHECK(*std::max_element(arrangement->begin(), arrangement->end()) <=
                  inner_->size());
}

RangeOrBitVector ArrangementStorage::Search(FilterOp op,
                                            SqlValue sql_val,
                                            Range in) const {
  PERFETTO_TP_TRACE(metatrace::Category::DB, "ArrangementStorage::Search");

  const auto& arrangement = *arrangement_;
  PERFETTO_DCHECK(in.end <= arrangement.size());
  const auto [min, max] =
      std::minmax_element(arrangement.begin() + static_cast<int32_t>(in.start),
                          arrangement.begin() + static_cast<int32_t>(in.end));

  auto storage_result = inner_->Search(op, sql_val, Range(*min, *max + 1));
  BitVector::Builder builder(static_cast<uint32_t>(arrangement.size()));
  if (storage_result.IsRange()) {
    Range storage_range = std::move(storage_result).TakeIfRange();
    for (uint32_t i = 0; i < arrangement.size(); ++i) {
      builder.Append(storage_range.Contains(arrangement[i]));
    }
  } else {
    BitVector storage_bitvector = std::move(storage_result).TakeIfBitVector();
    for (uint32_t i = 0; i < arrangement.size(); ++i) {
      builder.Append(arrangement[i] < storage_bitvector.size() &&
                     storage_bitvector.IsSet(arrangement[i]));
    }
  }
  return RangeOrBitVector(std::move(builder).Build());
}

RangeOrBitVector ArrangementStorage::IndexSearch(FilterOp op,
                                                 SqlValue sql_val,
                                                 uint32_t* indices,
                                                 uint32_t indices_size,
                                                 bool sorted) const {
  PERFETTO_TP_TRACE(metatrace::Category::DB, "ArrangementStorage::IndexSearch");

  std::vector<uint32_t> storage_iv;
  for (uint32_t* it = indices; it != indices + indices_size; ++it) {
    storage_iv.push_back((*arrangement_)[*it]);
  }
  return inner_->IndexSearch(op, sql_val, storage_iv.data(),
                             static_cast<uint32_t>(storage_iv.size()), sorted);
}

void ArrangementStorage::StableSort(uint32_t*, uint32_t) const {
  // TODO(b/307482437): Implement.
  PERFETTO_FATAL("Not implemented");
}

void ArrangementStorage::Sort(uint32_t*, uint32_t) const {
  // TODO(b/307482437): Implement.
  PERFETTO_FATAL("Not implemented");
}

void ArrangementStorage::Serialize(StorageProto* storage) const {
  auto* arrangement_storage = storage->set_arrangement_storage();
  arrangement_storage->set_values(
      reinterpret_cast<const uint8_t*>(arrangement_->data()),
      sizeof(uint32_t) * arrangement_->size());
  inner_->Serialize(arrangement_storage->set_storage());
}

}  // namespace storage
}  // namespace trace_processor
}  // namespace perfetto
