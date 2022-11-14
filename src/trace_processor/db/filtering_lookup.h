/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_DB_FILTERING_LOOKUP_H_
#define SRC_TRACE_PROCESSOR_DB_FILTERING_LOOKUP_H_

#include "src/trace_processor/db/column_storage.h"
#include "src/trace_processor/db/column_storage_overlay.h"
#include "src/trace_processor/db/filtering_core.h"

namespace perfetto {
namespace trace_processor {
namespace filtering {
namespace lookup {

template <typename StoredType>
struct StorageLookup {
  explicit StorageLookup(const ColumnStorage<StoredType>& s) : storage(s) {}

  std::pair<StoredType, bool> Lookup(uint32_t index) {
    return std::make_pair(storage.Get(index), true);
  }

  const ColumnStorage<StoredType>& storage;
};

template <typename T>
struct StorageLookup<base::Optional<T>> {
  explicit StorageLookup(const ColumnStorage<base::Optional<T>>& s)
      : storage(s) {}

  std::pair<T, bool> Lookup(uint32_t index) {
    if (!storage.non_null_bit_vector().IsSet(index)) {
      return std::make_pair(0, false);
    }

    if (storage.IsDense()) {
      return std::make_pair(storage.non_null_vector()[index], true);
    }

    uint32_t sparse_index = storage.non_null_bit_vector().CountSetBits(index);
    return std::make_pair(storage.non_null_vector()[sparse_index], true);
  }

  const ColumnStorage<base::Optional<T>>& storage;
};

template <OverlaySelector>
struct OverlayLookup;

template <>
struct OverlayLookup<kRange> {
  explicit OverlayLookup(const ColumnStorageOverlay& overlay)
      : range(overlay.selector().AsRange()) {}

  uint32_t Lookup(uint32_t index) { return range.start_index + index; }

  const RowMap::Range& range;
};

template <>
struct OverlayLookup<kBitVector> {
  explicit OverlayLookup(const ColumnStorageOverlay& overlay)
      : bit_vector(overlay.selector().AsBitVector()) {}

  uint32_t Lookup(uint32_t index) { return bit_vector.IndexOfNthSet(index); }

  const BitVector& bit_vector;
};

template <>
struct OverlayLookup<kIndexVector> {
  explicit OverlayLookup(const ColumnStorageOverlay& overlay)
      : index_vector(overlay.selector().AsIndexVector()) {}

  uint32_t Lookup(uint32_t index) { return index_vector[index]; }

  const std::vector<uint32_t>& index_vector;
};

template <ResultMode>
struct ResultLookup;

template <>
struct ResultLookup<kRange> {
  using Iterator = RowMap::RangeIterator;

  explicit ResultLookup(RowMap result) : range(result.AsRange()) {}

  Iterator Iterate() { return Iterator(range); }
  uint32_t size() { return range.end_index - range.start_index; }

  RowMap::Range range;
};

template <>
struct ResultLookup<kBitVector> {
  using Iterator = BitVector::SetBitsIterator;

  explicit ResultLookup(RowMap result)
      : bit_vector(std::move(result.AsBitVector())) {}

  Iterator Iterate() { return bit_vector.IterateSetBits(); }
  uint32_t size() { return bit_vector.CountSetBits(); }

  trace_processor::BitVector bit_vector;
};

template <>
struct ResultLookup<kIndexVector> {
  using Iterator = RowMap::IndexVectorIterator;

  explicit ResultLookup(RowMap result)
      : index_vector(std::move(result.AsIndexVector())) {}

  Iterator Iterate() { return RowMap::IndexVectorIterator(index_vector); }
  uint32_t size() { return static_cast<uint32_t>(index_vector.size()); }

  std::vector<uint32_t> index_vector;
};

template <typename StoredType,
          typename T,
          ComparativeOp op,
          OverlaySelector overlay_mode,
          ResultMode result_mode>
RowMap Filter(const ColumnStorage<StoredType>& storage,
              T val,
              const ColumnStorageOverlay& overlay,
              RowMap result) {
  ResultLookup<result_mode> r(std::move(result));
  OverlayLookup<overlay_mode> o(overlay);
  StorageLookup<StoredType> s(storage);

  Comparator<T, op> comparator;

  std::vector<uint32_t> result_vec;
  result_vec.reserve(r.size());
  for (auto it = r.Iterate(); it; it.Next()) {
    uint32_t overlay_index = it.index();
    uint32_t storage_index = o.Lookup(overlay_index);
    std::pair<T, bool> value = s.Lookup(storage_index);

    if (!value.second)
      continue;

    bool compared = comparator(value.first, val);
    if (!compared)
      continue;
    result_vec.emplace_back(overlay_index);
  }
  return RowMap(std::move(result_vec));
}

}  // namespace lookup
}  // namespace filtering
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_FILTERING_LOOKUP_H_
