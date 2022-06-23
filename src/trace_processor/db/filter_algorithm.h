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

#ifndef SRC_TRACE_PROCESSOR_DB_FILTER_ALGORITHM_H_
#define SRC_TRACE_PROCESSOR_DB_FILTER_ALGORITHM_H_

#include <algorithm>
#include <numeric>

#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/column_storage.h"

namespace perfetto {
namespace trace_processor {

namespace column_rowmap {

struct Range {
  std::pair<uint32_t, uint32_t> StorageFilterBounds(uint32_t start,
                                                    uint32_t end) const {
    return std::make_pair(start, end);
  }
  uint32_t StorageOffset() { return range.start_index; }
  void Harmonize(uint32_t, uint32_t, BitVector&) const {}
  uint32_t Get(uint32_t i) const { return range.start_index + i; }

  const RowMap::Range& range;
};

struct BitVector {
  std::pair<uint32_t, uint32_t> StorageFilterBounds(uint32_t start,
                                                    uint32_t end) const {
    return std::make_pair(bit_vector.IndexOfNthSet(start),
                          bit_vector.IndexOfNthSet(end - 1) + 1);
  }
  uint32_t StorageOffset() { return 0; }
  void Harmonize(uint32_t, uint32_t, trace_processor::BitVector& bv) const {
    bv.ParallelExtractAndCompress(bit_vector);
  }
  uint32_t Get(uint32_t i) const { return bit_vector.IndexOfNthSet(i); }

  const trace_processor::BitVector& bit_vector;
};

struct IndexVector {
  std::pair<uint32_t, uint32_t> StorageFilterBounds(uint32_t start,
                                                    uint32_t end) const {
    auto min_max = std::minmax_element(index_vector.data() + start,
                                       index_vector.data() + end);
    return std::make_pair(*min_max.first, *min_max.second + 1);
  }
  uint32_t StorageOffset() { return 0; }
  void Harmonize(uint32_t start,
                 uint32_t end,
                 trace_processor::BitVector& bv) const {
    bv = trace_processor::BitVector::Range(start, end, [this, &bv](uint32_t i) {
      return bv.IsSet(index_vector[i]);
    });
  }

  uint32_t Get(uint32_t i) const { return index_vector[i]; }

  const std::vector<uint32_t>& index_vector;
};

};  // namespace column_rowmap

namespace result_rowmap {

struct Range {
  std::pair<uint32_t, uint32_t> IterationBounds() const {
    return std::make_pair(range.start_index, range.end_index);
  }
  RowMap Handle(trace_processor::BitVector bv) const {
    return RowMap(std::move(bv));
  }
  /*
  template <typename T, typename ColumnRowMap, typename StorageLookup>
  RowMap FilterInPlace(const std::vector<T>& deque,
                       ColumnRowMap c,
                       StorageLookup s,
                       FilterOp op,
                       T cmp) && {
    PERFETTO_DCHECK(op == FilterOp::kEq);

    if (range.end_index - range.start_index < 512) {
      std::vector<uint32_t> res;
      res.reserve(range.end_index - range.start_index);
      for (uint32_t i = range.start_index; i < range.end_index; ++i) {
        if (lambda(i)) {
          res.emplace_back(i);
        }
      }
      return RowMap(std::move(res));
    }

    auto bv = trace_processor::BitVector::Range(range.start_index,
                                                range.end_index, lambda);
    return RowMap(std::move(bv));
  }
  */

  RowMap::Range range;
};

struct BitVector {
  std::pair<uint32_t, uint32_t> IterationBounds() const {
    return std::make_pair(
        bit_vector.IndexOfNthSet(0),
        bit_vector.IndexOfNthSet(bit_vector.CountSetBits() - 1) + 1);
  }
  RowMap Handle(trace_processor::BitVector bv) && {
    bit_vector.Resize(bv.size());
    bit_vector.And(bv);
    return RowMap(std::move(bit_vector));
  }
  /*
  template <typename T, typename ColumnRowMap, typename StorageLookup>
  RowMap FilterInPlace(const std::vector<T>& deque,
                       ColumnRowMap c,
                       StorageLookup s,
                       FilterOp op,
                       T cmp) && {
    PERFETTO_DCHECK(op == FilterOp::kEq);

    std::vector<uint32_t> res;
    for (auto it = bit_vector.IterateSetBits(); it; it.Next()) {
      uint32_t storage_idx = c.Get(it.index());
      if
    }
    bit_vector.UpdateSetBits(bv);
    return RowMap(std::move(bit_vector));
  }
  */

  trace_processor::BitVector bit_vector;
};

struct IndexVector {
  std::pair<uint32_t, uint32_t> IterationBounds() const {
    if (index_vector.empty()) {
      return std::make_pair(0, 0);
    }
    return std::make_pair(index_vector.front(), index_vector.back() + 1);
  }
  RowMap Handle(trace_processor::BitVector bv) && {
    auto it = std::remove_if(
        index_vector.begin(), index_vector.end(),
        [&bv](uint32_t i) { return i >= bv.size() || !bv.IsSet(i); });
    index_vector.erase(it, index_vector.end());
    return RowMap(std::move(index_vector));
  }
  template <typename Predicate>
  RowMap LookupFilter(Predicate p) && {
    auto it =
        std::remove_if(index_vector.begin(), index_vector.end(), std::not1(p));
    index_vector.erase(it, index_vector.end());
    return RowMap(std::move(index_vector));
  }

  std::vector<uint32_t> index_vector;
};

};  // namespace result_rowmap

struct NonNullLookup {
  uint32_t Get(uint32_t i) { return i; }
  bool IsNonNull(uint32_t) { return true; }
};

struct DenseLookup {
  uint32_t Get(uint32_t i) { return i; }
  bool IsNonNull(uint32_t i) { return non_null_bv.IsSet(i); }

  const BitVector& non_null_bv;
};

struct SparseLookup {
  uint32_t Get(uint32_t i) { return non_null_bv.CountSetBits(i); }
  bool IsNonNull(uint32_t i) { return non_null_bv.IsSet(i); }

  const BitVector& non_null_bv;
};

template <typename T>
BitVector LinearFilter(const std::vector<T>& v,
                       uint32_t offset,
                       uint32_t start,
                       uint32_t end,
                       perfetto::trace_processor::FilterOp op,
                       T compare) {
  switch (op) {
    case FilterOp::kEq:
      return BitVector::Range(start, end, [&v, compare, offset](uint32_t i) {
        return v[offset + i] == compare;
      });
    case FilterOp::kLt:
      return BitVector::Range(start, end, [&v, compare, offset](uint32_t i) {
        return v[offset + i] < compare;
      });
    case FilterOp::kGe:
    case FilterOp::kIsNotNull:
    case FilterOp::kIsNull:
    case FilterOp::kGt:
    case FilterOp::kNe:
    case FilterOp::kLe:
      PERFETTO_FATAL("Not implemented");
  }
}

template <typename T>
BitVector LinearFilter(const ColumnStorage<T>& storage,
                       uint32_t offset,
                       uint32_t start_idx,
                       uint32_t end_idx,
                       FilterOp op,
                       T cmp) {
  return LinearFilter(storage.deque(), offset, start_idx, end_idx, op, cmp);
}

template <typename T>
BitVector LinearFilter(const ColumnStorage<base::Optional<T>>& storage,
                       uint32_t offset,
                       uint32_t start_idx,
                       uint32_t end_idx,
                       FilterOp op,
                       T cmp) {
  const auto& non_null = storage.non_null_for_testing();
  const auto& non_null_bv = storage.non_null_bit_vector_for_testing();

  if (storage.IsDense()) {
    BitVector bv = LinearFilter(non_null, offset, start_idx, end_idx, op, cmp);
    bv.Resize(non_null_bv.size());
    bv.And(non_null_bv);
    bv.Resize(end_idx);
    return bv;
  }

  uint32_t non_null_start = non_null_bv.CountSetBits(offset + start_idx);
  uint32_t non_null_end = non_null_bv.CountSetBits(offset + end_idx);

  BitVector bv =
      LinearFilter(non_null, 0, non_null_start, non_null_end, op, cmp);

  BitVector copy = non_null_bv.Copy();
  copy.Resize(offset + end_idx);
  copy.UpdateSetBits(bv);
  copy.DropFirst(offset);
  return copy;
}

template <typename Storage,
          typename ColumnRowMap,
          typename ResultRowMap,
          typename T>
RowMap LinearFilter(const Storage& s,
                    ColumnRowMap c,
                    ResultRowMap r,
                    FilterOp op,
                    T cmp) {
  uint32_t start_idx;
  uint32_t end_idx;

  std::pair<uint32_t, uint32_t> bounds = r.IterationBounds();
  uint32_t offset = c.StorageOffset();
  std::tie(start_idx, end_idx) =
      c.StorageFilterBounds(bounds.first, bounds.second);

  BitVector bv = LinearFilter(s, offset, start_idx, end_idx, op, cmp);
  c.Harmonize(bounds.first, bounds.second, bv);
  return std::move(r).Handle(std::move(bv));
}

/*
template <typename ColumnRowMap, typename StorageLookup>
struct LookupCombiner {
  std::pair<bool, uint32_t> LookupFunction(uint32_t i) {
    uint32_t storage_idx = c.Get(i);
    bool non_null = s.IsNonNull(storage_idx);
    uint32_t res = non_null ? s.Get(storage_idx) : 0;
    return std::make_pair(non_null, res);
  }

  ColumnRowMap c;
  StorageLookup s;
};

template <typename T, typename ColumnRowMap, typename ResultRowMap>
RowMap LookupFilter(const ColumnStorage<T>& storage,
                    ColumnRowMap c,
                    ResultRowMap r,
                    FilterOp op,
                    T cmp) {
  return std::move(r).LookupFilter(storage.deque(), c, NonNullLookup{}, op,
                                   cmp);
}

template <typename T, typename ColumnRowMap, typename ResultRowMap>
RowMap LookupFilter(const ColumnStorage<base::Optional<T>>& storage,
                    ColumnRowMap c,
                    ResultRowMap r,
                    FilterOp op,
                    T cmp) {
  const auto& non_null = storage.non_null_for_testing();
  const auto& non_null_bv = storage.non_null_bit_vector_for_testing();

  if (storage.IsDense()) {
    return std::move(r).LookupFilter(non_null, c, DenseLookup{non_null_bv}, op,
                                     cmp);
  }
  return std::move(r).LookupFilter(non_null, c, SparseLookup{non_null_bv}, op,
                                   cmp);
}
*/

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_FILTER_ALGORITHM_H_
