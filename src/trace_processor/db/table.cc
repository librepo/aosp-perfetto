/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/trace_processor/db/table.h"

#include <immintrin.h>

namespace perfetto {
namespace trace_processor {

void FilterInt(const RowMap& in,
               RowMap* out,
               const ColumnStorage<uint32_t>& data,
               uint32_t res);
void FilterIntFaster(const RowMap& in,
                     RowMap* out,
                     const ColumnStorage<uint32_t>& data,
                     uint32_t res);

inline uint64_t u8tou64(std::array<uint8_t, 8>& r) {
  uint64_t u64;
  memcpy(&u64, r.begin(), sizeof(u64));
  return u64;
}

void FilterInt(const RowMap& in,
               RowMap* out,
               const ColumnStorage<uint32_t>& data,
               uint32_t res) {
  PERFETTO_CHECK(in.IsRange());
  PERFETTO_CHECK(out->IsRange());

  static constexpr uint8_t kIterations = 8;
  static constexpr uint8_t kProcessed = (256 / 32);
  static constexpr uint8_t kIndices = kProcessed * kIterations;

  uint32_t out_size = out->size();

  uint32_t div = out_size / kIndices;
  uint32_t mod = out_size % kIndices;

  uint32_t div_mul = div * kIndices;

  __m256i n = _mm256_set1_epi32(static_cast<int32_t>(res));

  BitVector::Builder builder(div_mul);

  for (uint32_t o = 0; o < div_mul; o += kIndices) {
    alignas(32) std::array<uint32_t, kIndices> indices;
    alignas(32) std::array<uint32_t, kIndices> values;
    in.ToArray(indices.begin(), indices.end(), o);
    for (uint32_t i = 0; i < kIndices; ++i) {
      values[i] = data.Get(indices[i]);
    }

    std::array<uint8_t, kIterations> mask;
    uint32_t* offset = values.begin();
    for (uint32_t i = 0; i < kIterations; ++i) {
      __m256i h = _mm256_load_si256(reinterpret_cast<__m256i*>(offset));
      __m256i r = _mm256_cmpeq_epi32(n, h);
      int m = _mm256_movemask_epi8(r);
      mask[i] =
          static_cast<uint8_t>(_pext_u32(static_cast<uint32_t>(m), 0x88888888));
      offset += kProcessed;
    }
    builder.AppendWord(u8tou64(mask));
  }

  BitVector bv = std::move(builder).Build();

  alignas(32) std::array<uint32_t, kIndices> indices;
  in.ToArray(indices.begin(), indices.begin() + mod, div_mul);
  for (uint32_t i = 0; i < mod; ++i) {
    if (res == data.Get(indices[i])) {
      bv.AppendTrue();
    } else {
      bv.AppendFalse();
    }
  }
  *out = RowMap(std::move(bv));
}

inline uint32_t RoundUpToMultipleOfPowerOfTwo(uint32_t v, uint32_t multiple) {
  PERFETTO_DCHECK((multiple & (multiple - 1)) == 0);
  return (v + (multiple - 1)) & (-multiple);
}

template <typename T>
inline BitVector FilterAutoVec(const std::vector<T>& data, T res) {
  static constexpr uint8_t kTotalBitsNeeded = 64;

  uint32_t rounded = RoundUpToMultipleOfPowerOfTwo(
      static_cast<uint32_t>(data.size()), kTotalBitsNeeded);
  uint32_t div_mul = ((rounded / kTotalBitsNeeded) - 1) * kTotalBitsNeeded;

  BitVector::Builder builder(div_mul);
  for (uint32_t i = 0; i < div_mul; i += kTotalBitsNeeded) {
    uint64_t m = 0;
    for (uint32_t k = 0; k < 64; ++k) {
      m |= static_cast<uint64_t>(data[i + k] == res) << k;
    }
    builder.AppendWord(m);
  }

  uint64_t m = 0;
  for (uint32_t i = 0; i < data.size() - div_mul; ++i) {
    m |= static_cast<uint64_t>(data[i + div_mul] == res) << i;
  }
  builder.AppendWord(m);
  return std::move(builder).Build();
}

PERFETTO_NO_INLINE inline void Iterate(const uint32_t* offset,
                                       __m256i& n,
                                       std::array<uint8_t, 8>& mask) {
  static constexpr uint8_t kIterations = 8;
  static constexpr uint8_t kProcessed = (256 / 32);

  for (uint32_t i = 0; i < kIterations; ++i) {
    __m256i h = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(offset));
    __m256i r = _mm256_cmpeq_epi32(n, h);
    int m = _mm256_movemask_epi8(r);
    mask[i] =
        static_cast<uint8_t>(_pext_u32(static_cast<uint32_t>(m), 0x88888888));
    offset += kProcessed;
  }
}

template <typename T>
class Compare {};

void FilterIntFaster(const RowMap&,
                     RowMap* out,
                     const ColumnStorage<uint32_t>& data,
                     uint32_t res) {
  PERFETTO_CHECK(out->IsRange());

  static constexpr uint8_t kIterations = 8;
  static constexpr uint8_t kProcessed = (256 / 32);
  static constexpr uint8_t kIndices = kProcessed * kIterations;

  uint32_t out_size = out->size();

  uint32_t div = out_size / kIndices;
  uint32_t mod = out_size % kIndices;

  uint32_t div_mul = div * kIndices;

  __m256i n = _mm256_set1_epi32(static_cast<int32_t>(res));

  BitVector::Builder builder(div_mul);

  for (uint32_t o = 0; o < div_mul; o += kIndices) {
    std::array<uint8_t, kIterations> mask;
    const uint32_t* offset = &data.vector()[o];
    Iterate(offset, n, mask);
    builder.AppendWord(u8tou64(mask));
  }

  BitVector bv = std::move(builder).Build();

  for (uint32_t i = div_mul; i < div_mul + mod; ++i) {
    if (res == data.Get(i)) {
      bv.AppendTrue();
    } else {
      bv.AppendFalse();
    }
  }
  *out = RowMap(std::move(bv));
}

BitVector FilterIntFastest(const std::vector<uint32_t>& data, uint32_t res);

BitVector FilterIntFastest(const std::vector<uint32_t>& data, uint32_t res) {
  static constexpr uint8_t kIterations = 8;
  static constexpr uint8_t kProcessed = (256 / 32);
  static constexpr uint8_t kIndices = kProcessed * kIterations;

  uint32_t div = static_cast<uint32_t>(data.size()) / kIndices;
  uint32_t mod = data.size() % kIndices;

  uint32_t div_mul = div * kIndices;

  __m256i n = _mm256_set1_epi32(static_cast<int32_t>(res));

  BitVector::Builder builder(div_mul);

  for (uint32_t o = 0; o < div_mul; o += kIndices) {
    std::array<uint8_t, kIterations> mask;
    const uint32_t* offset = &data[o];
    for (uint32_t i = 0; i < kIterations; ++i) {
      __m256i h = _mm256_load_si256(reinterpret_cast<const __m256i*>(offset));
      __m256i r = _mm256_cmpeq_epi32(n, h);
      int m = _mm256_movemask_epi8(r);
      mask[i] =
          static_cast<uint8_t>(_pext_u32(static_cast<uint32_t>(m), 0x88888888));
      offset += kProcessed;
    }
    builder.AppendWord(u8tou64(mask));
  }

  BitVector bv = std::move(builder).Build();
  for (uint32_t i = div_mul; i < div_mul + mod; ++i) {
    if (res == data[i]) {
      bv.AppendTrue();
    } else {
      bv.AppendFalse();
    }
  }
  return bv;
}

Table::Table() = default;
Table::~Table() = default;

Table::Table(StringPool* pool) : string_pool_(pool) {}

Table& Table::operator=(Table&& other) noexcept {
  row_count_ = other.row_count_;
  string_pool_ = other.string_pool_;

  row_maps_ = std::move(other.row_maps_);
  columns_ = std::move(other.columns_);
  for (Column& col : columns_) {
    col.table_ = this;
  }
  return *this;
}

Table Table::Copy() const {
  Table table = CopyExceptRowMaps();
  for (const RowMap& rm : row_maps_) {
    table.row_maps_.emplace_back(rm.Copy());
  }
  return table;
}

Table Table::CopyExceptRowMaps() const {
  Table table(string_pool_);
  table.row_count_ = row_count_;
  for (const Column& col : columns_) {
    table.columns_.emplace_back(col, &table, col.index_in_table(),
                                col.row_map_idx_);
  }
  return table;
}

Table Table::Sort(const std::vector<Order>& od) const {
  if (od.empty())
    return Copy();

  // Return a copy if there is a single constraint to sort the table
  // by a column which is already sorted.
  const auto& first_col = GetColumn(od.front().col_idx);
  if (od.size() == 1 && first_col.IsSorted() && !od.front().desc)
    return Copy();

  // Build an index vector with all the indices for the first |size_| rows.
  std::vector<uint32_t> idx(row_count_);

  if (od.size() == 1 && first_col.IsSorted()) {
    // We special case a single constraint in descending order as this
    // happens any time the |max| function is used in SQLite. We can be
    // more efficient as this column is already sorted so we simply need
    // to reverse the order of this column.
    PERFETTO_DCHECK(od.front().desc);
    std::iota(idx.rbegin(), idx.rend(), 0);
  } else {
    // As our data is columnar, it's always more efficient to sort one column
    // at a time rather than try and sort lexiographically all at once.
    // To preserve correctness, we need to stably sort the index vector once
    // for each order by in *reverse* order. Reverse order is important as it
    // preserves the lexiographical property.
    //
    // For example, suppose we have the following:
    // Table {
    //   Column x;
    //   Column y
    //   Column z;
    // }
    //
    // Then, to sort "y asc, x desc", we could do one of two things:
    //  1) sort the index vector all at once and on each index, we compare
    //     y then z. This is slow as the data is columnar and we need to
    //     repeatedly branch inside each column.
    //  2) we can stably sort first on x desc and then sort on y asc. This will
    //     first put all the x in the correct order such that when we sort on
    //     y asc, we will have the correct order of x where y is the same (since
    //     the sort is stable).
    //
    // TODO(lalitm): it is possible that we could sort the last constraint (i.e.
    // the first constraint in the below loop) in a non-stable way. However,
    // this is more subtle than it appears as we would then need special
    // handling where there are order bys on a column which is already sorted
    // (e.g. ts, id). Investigate whether the performance gains from this are
    // worthwhile. This also needs changes to the constraint modification logic
    // in DbSqliteTable which currently eliminates constraints on sorted
    // columns.
    std::iota(idx.begin(), idx.end(), 0);
    for (auto it = od.rbegin(); it != od.rend(); ++it) {
      columns_[it->col_idx].StableSort(it->desc, &idx);
    }
  }

  // Return a copy of this table with the RowMaps using the computed ordered
  // RowMap.
  Table table = CopyExceptRowMaps();
  RowMap rm(std::move(idx));
  for (const RowMap& map : row_maps_) {
    table.row_maps_.emplace_back(map.SelectRows(rm));
    PERFETTO_DCHECK(table.row_maps_.back().size() == table.row_count());
  }

  // Remove the sorted and row set flags from all the columns.
  for (auto& col : table.columns_) {
    col.flags_ &= ~Column::Flag::kSorted;
    col.flags_ &= ~Column::Flag::kSetId;
  }

  // For the first order by, make the column flag itself as sorted but
  // only if the sort was in ascending order.
  if (!od.front().desc) {
    table.columns_[od.front().col_idx].flags_ |= Column::Flag::kSorted;
  }

  return table;
}

}  // namespace trace_processor
}  // namespace perfetto
