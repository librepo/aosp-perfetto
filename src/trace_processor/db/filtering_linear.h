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

#ifndef SRC_TRACE_PROCESSOR_DB_FILTERING_LINEAR_H_
#define SRC_TRACE_PROCESSOR_DB_FILTERING_LINEAR_H_

#include "src/trace_processor/db/column_storage.h"
#include "src/trace_processor/db/column_storage_overlay.h"
#include "src/trace_processor/db/filtering_core.h"

namespace perfetto {
namespace trace_processor {
namespace filtering {
namespace linear {

template <typename T, ComparativeOp op>
BitVector Filter(const T* bitvector_start,
                 const T* start,
                 const T* end,
                 T val) {
  PERFETTO_DCHECK(bitvector_start <= start);
  PERFETTO_DCHECK(start <= end);

  static constexpr uint8_t kBitsInWord = 64;
  Comparator<T, op> comparator;

  BitVector::Builder builder(static_cast<uint32_t>(end - bitvector_start));
  builder.Skip(static_cast<uint32_t>(start - bitvector_start));

  // Slow path: we compare <64 elements and append to get us to a word
  // boundary.
  uint32_t bits_until_fast_path = builder.BitsUntilWordBoundaryOrFull();
  for (uint32_t i = 0; i < bits_until_fast_path; ++i) {
    builder.Append(comparator(start[i], val));
  }

  // Fast path: we compare as many groups of 64 elements as we can.
  // This should be very easy for the compiler to auto-vectorize.
  const T* fast_path_ptr = start + bits_until_fast_path;
  uint32_t bits_in_fast_path = builder.BitsInCompleteWordsUntilFull();
  for (uint32_t i = 0; i < bits_in_fast_path; i += kBitsInWord) {
    uint64_t word = 0;
    for (uint32_t k = 0; k < kBitsInWord; ++k) {
      bool compared = comparator(fast_path_ptr[i + k], val);
      word |= static_cast<uint64_t>(compared) << k;
    }
    builder.AppendWord(word);
  }

  // Slow path: we compare <64 elements and append to fill the Builder.
  const T* fill_ptr = fast_path_ptr + bits_in_fast_path;
  uint32_t bits_until_full = builder.BitsUntilFull();
  for (uint32_t i = 0; i < bits_until_full; ++i) {
    builder.Append(comparator(fill_ptr[i], val));
  }
  return std::move(builder).Build();
}

struct OverlayBounds {
  uint32_t overlay_start_index = 0;
  uint32_t overlay_end_index = 0;
};

struct StorageBounds {
  uint32_t storage_start_index = 0;
  uint32_t storage_end_index = 0;
  uint32_t storage_bitvector_start_index = 0;
};

template <typename T>
struct PtrBounds {
  const T* iteration_start = nullptr;
  const T* iteration_end = nullptr;
  const T* bitvector_start = nullptr;
};

template <typename StoredType>
struct StorageTranslator {
  explicit StorageTranslator(const ColumnStorage<StoredType>& s) : storage(s) {}

  PtrBounds<StoredType> StorageBoundsToPtrBounds(const StorageBounds& s) {
    const StoredType* ptr = storage.vector().data();
    PtrBounds<StoredType> bounds;
    bounds.iteration_start = ptr + s.storage_start_index;
    bounds.iteration_end = ptr + s.storage_end_index;
    bounds.bitvector_start = ptr + s.storage_bitvector_start_index;
    return bounds;
  }

  BitVector PtrBitVectorToStorageBitVector(const StorageBounds&, BitVector bv) {
    return bv;
  }

  const ColumnStorage<StoredType>& storage;
};

template <typename T>
struct StorageTranslator<base::Optional<T>> {
  explicit StorageTranslator(const ColumnStorage<base::Optional<T>>& s)
      : storage(s) {}

  PtrBounds<T> StorageBoundsToPtrBounds(const StorageBounds& s) {
    const T* ptr = storage.non_null_vector().data();
    PtrBounds<T> bounds;
    if (storage.IsDense()) {
      bounds.iteration_start = ptr + s.storage_start_index;
      bounds.iteration_end = ptr + s.storage_end_index;
      bounds.bitvector_start = ptr + s.storage_bitvector_start_index;
      return bounds;
    }

    const BitVector& non_null_bv = storage.non_null_bit_vector();

    bounds.iteration_start =
        ptr + non_null_bv.CountSetBits(s.storage_start_index);
    bounds.iteration_end = ptr + non_null_bv.CountSetBits(s.storage_end_index);
    bounds.bitvector_start =
        ptr + non_null_bv.CountSetBits(s.storage_bitvector_start_index);
    return bounds;
  }

  BitVector PtrBitVectorToStorageBitVector(const StorageBounds& s,
                                           BitVector bv) {
    const BitVector& non_null_bv = storage.non_null_bit_vector();
    if (storage.IsDense()) {
      bv.And(non_null_bv);
      return bv;
    }

    BitVector copy = non_null_bv.Copy();
    copy.SelectRange(s.storage_bitvector_start_index, s.storage_end_index);
    copy.UpdateSetBits(bv);
    return copy;
  }

  const ColumnStorage<base::Optional<T>>& storage;
};

template <OverlaySelector>
struct OverlayTranslator;

template <>
struct OverlayTranslator<kRange> {
  explicit OverlayTranslator(const ColumnStorageOverlay& overlay)
      : range(overlay.selector().AsRange()) {}

  StorageBounds OverlayBoundsToStorageBounds(const OverlayBounds& o) const {
    StorageBounds bounds;
    bounds.storage_start_index = range.start_index + o.overlay_start_index;
    bounds.storage_end_index = range.start_index + o.overlay_end_index;
    bounds.storage_bitvector_start_index = range.start_index;
    return bounds;
  }

  BitVector StorageBitVectorToOverlayBitVector(const OverlayBounds&,
                                               BitVector bv) const {
    return bv;
  }

  const RowMap::Range& range;
};

template <>
struct OverlayTranslator<kBitVector> {
  explicit OverlayTranslator(const ColumnStorageOverlay& overlay)
      : bit_vector(overlay.selector().AsBitVector()) {}

  StorageBounds OverlayBoundsToStorageBounds(const OverlayBounds& o) const {
    if (o.overlay_end_index == 0)
      return StorageBounds{};

    StorageBounds bounds;
    bounds.storage_start_index =
        bit_vector.IndexOfNthSet(o.overlay_start_index);
    bounds.storage_end_index =
        bit_vector.IndexOfNthSet(o.overlay_end_index - 1) + 1;
    bounds.storage_bitvector_start_index = 0;
    return bounds;
  }

  BitVector StorageBitVectorToOverlayBitVector(const OverlayBounds&,
                                               BitVector bv) const {
    bv.ParallelExtractAndCompress(bit_vector);
    return bv;
  }

  const BitVector& bit_vector;
};

template <>
struct OverlayTranslator<kIndexVector> {
  explicit OverlayTranslator(const ColumnStorageOverlay& overlay)
      : index_vector(overlay.selector().AsIndexVector()) {}

  StorageBounds OverlayBoundsToStorageBounds(const OverlayBounds& o) const {
    if (o.overlay_end_index == 0)
      return StorageBounds{};

    auto min_max =
        std::minmax_element(index_vector.data() + o.overlay_start_index,
                            index_vector.data() + o.overlay_end_index);
    StorageBounds bounds;
    bounds.storage_start_index = *min_max.first;
    bounds.storage_end_index = *min_max.second + 1;
    bounds.storage_bitvector_start_index = 0;
    return bounds;
  }

  BitVector StorageBitVectorToOverlayBitVector(const OverlayBounds& o,
                                               BitVector bv) const {
    return trace_processor::BitVector::Range(
        o.overlay_start_index, o.overlay_end_index,
        [this, &bv](uint32_t i) { return bv.IsSet(index_vector[i]); });
  }

  const std::vector<uint32_t>& index_vector;
};

template <ResultMode>
struct ResultTranslator;

template <>
struct ResultTranslator<kRange> {
  explicit ResultTranslator(RowMap result) : range(result.AsRange()) {}

  OverlayBounds GetOverlayBounds() const {
    OverlayBounds bounds;
    bounds.overlay_start_index = range.start_index;
    bounds.overlay_end_index = range.end_index;
    return bounds;
  }

  RowMap ReconcileWithCurrentResult(trace_processor::BitVector bv) const {
    return RowMap(std::move(bv));
  }

  RowMap::Range range;
};

template <>
struct ResultTranslator<kBitVector> {
  explicit ResultTranslator(RowMap result)
      : bit_vector(std::move(result.AsBitVector())) {}

  OverlayBounds GetOverlayBounds() const {
    uint32_t set_count = bit_vector.CountSetBits();
    OverlayBounds bounds;
    if (set_count == 0)
      return bounds;
    bounds.overlay_start_index = bit_vector.IndexOfNthSet(0);
    bounds.overlay_end_index = bit_vector.IndexOfNthSet(set_count - 1) + 1;
    return bounds;
  }

  RowMap ReconcileWithCurrentResult(trace_processor::BitVector bv) && {
    bv.And(bit_vector);
    return RowMap(std::move(bv));
  }

  trace_processor::BitVector bit_vector;
};

template <>
struct ResultTranslator<kIndexVector> {
  explicit ResultTranslator(RowMap result)
      : index_vector(std::move(result.AsIndexVector())) {}

  OverlayBounds GetOverlayBounds() const {
    OverlayBounds bounds;
    if (index_vector.empty())
      return bounds;
    bounds.overlay_start_index = index_vector.front();
    bounds.overlay_end_index = index_vector.back() + 1;
    return bounds;
  }

  RowMap ReconcileWithCurrentResult(trace_processor::BitVector bv) && {
    auto it = std::remove_if(
        index_vector.begin(), index_vector.end(),
        [&bv](uint32_t i) { return i >= bv.size() || !bv.IsSet(i); });
    index_vector.erase(it, index_vector.end());
    return RowMap(std::move(index_vector));
  }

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
  ResultTranslator<result_mode> r(std::move(result));
  OverlayTranslator<overlay_mode> o(overlay);
  StorageTranslator<StoredType> s(storage);

  OverlayBounds overlay_bounds = r.GetOverlayBounds();
  StorageBounds storage_bounds = o.OverlayBoundsToStorageBounds(overlay_bounds);
  PtrBounds<T> ptr_bounds = s.StorageBoundsToPtrBounds(storage_bounds);

  BitVector bv =
      Filter<T, op>(ptr_bounds.bitvector_start, ptr_bounds.iteration_start,
                    ptr_bounds.iteration_end, val);

  bv = s.PtrBitVectorToStorageBitVector(storage_bounds, std::move(bv));
  bv = o.StorageBitVectorToOverlayBitVector(overlay_bounds, std::move(bv));
  return std::move(r).ReconcileWithCurrentResult(std::move(bv));
}

}  // namespace linear
}  // namespace filtering
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_FILTERING_LINEAR_H_
