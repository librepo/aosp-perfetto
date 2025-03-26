/*
 * Copyright (C) 2025 The Android Open Source Project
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

#include "src/trace_processor/dataframe/dataframe.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/small_vector.h"
#include "perfetto/public/compiler.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/dataframe/containers.h"
#include "src/trace_processor/dataframe/memory.h"

namespace perfetto::trace_processor::dataframe {
namespace impl {
namespace {

using base::unchecked_get;

Storage MakeStorage(const ColumnSpec& c) {
  switch (c.content.index()) {
    case types::Content::GetTypeIndex<types::Identity>():
      return Storage::Identity{};
    case types::Content::GetTypeIndex<types::Uint32>():
      return FlexVector<uint32_t>{};
    case types::Content::GetTypeIndex<types::Int32>():
      return FlexVector<int32_t>{};
    case types::Content::GetTypeIndex<types::Int64>():
      return FlexVector<int64_t>{};
    case types::Content::GetTypeIndex<types::Double>():
      return FlexVector<double>{};
    case types::Content::GetTypeIndex<types::String>():
      return FlexVector<StringPool::Id>{};
    default:
      PERFETTO_FATAL("Unreachable");
  }
}

Overlay MakeOverlay(const ColumnSpec& c) {
  switch (c.nullability.index()) {
    case types::Nullability::GetTypeIndex<types::SparseNull>():
      return Overlay::SparseNull{BitVector{}};
    case types::Nullability::GetTypeIndex<types::DenseNull>():
      return Overlay::DenseNull{BitVector{}};
    case types::Nullability::GetTypeIndex<types::NonNull>():
      return Overlay::None{};
    default:
      PERFETTO_FATAL("Unreachable");
  }
}

std::pair<types::BoundModifier, types::EqLbUb> GetSortedFilterArgs(
    const types::RangeOp& op) {
  switch (op.index()) {
    case types::EqLbUb::GetTypeIndex<types::EqualRange>():
      return std::make_pair(types::Both{}, types::EqualRange{});
    case types::RangeOp::GetTypeIndex<types::Lt>():
      return std::make_pair(types::End{}, types::UpperBound{});
    case types::RangeOp::GetTypeIndex<types::Le>():
      return std::make_pair(types::End{}, types::LowerBound{});
    case types::RangeOp::GetTypeIndex<types::Gt>():
      return std::make_pair(types::Begin{}, types::UpperBound{});
    case types::RangeOp::GetTypeIndex<types::Ge>():
      return std::make_pair(types::Begin{}, types::LowerBound{});
    default:
      PERFETTO_FATAL("Unreachable");
  }
}

uint32_t FilterPreference(const FilterSpec& fs, const ColumnSpec& col) {
  enum AbsolutePreference : uint32_t {
    kIdentityEq,
    kIdentityRangeCompatible,
    kNumericSetIdEq,
    kNumericSortedEq,
    kNumericRangeCompatible,
    kStringSortedEq,
    kStringRangeCompatible,
    kMax,
  };
  const auto& op = fs.op;
  const auto& c = col.content;
  const auto& n = col.nullability;
  const auto& s = col.sort_state;
  if (n.Is<types::NonNull>()) {
    if (c.Is<types::Identity>()) {
      if (op.Is<types::Eq>()) {
        return kIdentityEq;
      }
      if (op.IsAnyOf<types::LtLeGtGeOp>()) {
        return kIdentityRangeCompatible;
      }
    } else if (c.IsAnyOf<types::NumericContent>()) {
      if (op.Is<types::Eq>() && s.Is<types::SetIdSorted>()) {
        return kNumericSetIdEq;
      }
      if (op.Is<types::Eq>() && s.Is<types::Sorted>()) {
        return kNumericSortedEq;
      }
      if (op.IsAnyOf<types::LtLeGtGeOp>() && s.Is<types::Sorted>()) {
        return kNumericRangeCompatible;
      }
    } else if (c.Is<types::String>()) {
      if (op.Is<types::Eq>() && s.Is<types::Sorted>()) {
        return kStringSortedEq;
      }
      if (op.IsAnyOf<types::LtLeGtGeOp>() && s.Is<types::Sorted>()) {
        return kStringRangeCompatible;
      }
    }
  }
  return kMax;
}

struct QueryPlanBuilder {
 public:
  QueryPlanBuilder(uint32_t row_count, const std::vector<Column>& columns)
      : max_row_count_(row_count),
        columns_(columns),
        column_states_(columns.size()) {
    reg::RwHandle<Range> range{register_count_++};
    {
      using B = bytecode::InitRange;
      auto& ir = AddOpcode<B>();
      ir.arg<B::size>() = max_row_count_;
      ir.arg<B::dest_register>() = range;
    }
    indices_reg_ = range;
  }

  void Filter(std::vector<FilterSpec>& specs) {
    std::sort(specs.begin(), specs.end(),
              [this](const FilterSpec& a, const FilterSpec& b) {
                const auto& a_col = columns_[a.column_index];
                const auto& b_col = columns_[b.column_index];
                return std::make_tuple(FilterPreference(a, a_col.spec),
                                       a.column_index) <
                       std::make_tuple(FilterPreference(b, b_col.spec),
                                       b.column_index);
              });
    for (FilterSpec& c : specs) {
      const Column& col = columns_[c.column_index];
      const auto& content = col.spec.content;
      if (auto null_op = c.op.TryDowncast<types::NullOp>(); null_op) {
        NullConstraint(*null_op, c);
        continue;
      }
      auto non_null_op = c.op.TryDowncast<types::NonNullOp>();
      PERFETTO_CHECK(non_null_op);
      reg::RwHandle<CoercedResult> coerced_result{register_count_++};
      {
        using B = bytecode::CoerceValueBase;
        auto& bc =
            AddOpcode<B>(bytecode::Index<bytecode::CoerceValue>(content));
        bc.arg<B::fval_handle>() = {plan_.init.filter_value_count};
        bc.arg<B::write_register>() = coerced_result;
        bc.arg<B::op>() = *non_null_op;
        c.value_index = plan_.init.filter_value_count++;
      }
      if (TrySortedConstraint(c, content, *non_null_op, coerced_result)) {
        continue;
      }
      if (const auto& n = content.TryDowncast<types::NonStringContent>(); n) {
        if (auto op = c.op.TryDowncast<types::NonStringOp>(); op) {
          NonStringConstraint(c, *n, *op, coerced_result);
        } else {
          SetGuaranteedToBeEmpty();
        }
        continue;
      }
      PERFETTO_CHECK(content.Is<types::String>());
      auto op = c.op.TryDowncast<types::StringOp>();
      PERFETTO_CHECK(op);
      StringConstraint(c, *op, coerced_result);
    }
  }

  void Output(uint64_t cols_used) {
    struct ColAndOffset {
      uint32_t col;
      uint32_t offset;
    };

    base::SmallVector<ColAndOffset, 64> null_cols;
    plan_.init.output_per_row = 1;
    for (uint32_t i = 0; i < 64; ++i, cols_used >>= 1) {
      if ((cols_used & 1u) == 0) {
        continue;
      }
      const auto& col = columns_[i];
      switch (col.spec.nullability.index()) {
        case types::Nullability::GetTypeIndex<types::SparseNull>():
        case types::Nullability::GetTypeIndex<types::DenseNull>():
          null_cols.emplace_back(ColAndOffset{i, plan_.init.output_per_row});
          plan_.init.col_to_output_offset[i] = plan_.init.output_per_row++;
          break;
        case types::Nullability::GetTypeIndex<types::NonNull>():
          plan_.init.col_to_output_offset[i] = 0;
          break;
        default:
          PERFETTO_FATAL("Unreachable");
      }
    }

    auto in_memory_indices = EnsureIndicesAreInMemory();
    reg::ReadHandle<Memory::Region> storage_indices_register;
    if (plan_.init.output_per_row > 1) {
      auto alloc = allocator_.Alloc(max_row_count_);
      reg::RwHandle<Memory::Region> new_reg{register_count_++};
      {
        using B = bytecode::RegionFromOffsets;
        auto& bc = AddOpcode<B>();
        bc.arg<B::start>() = alloc.b();
        bc.arg<B::end>() = alloc.e();
        bc.arg<B::dest_register>() = new_reg;
      }
      {
        using B = bytecode::StrideExpandedCopy;
        auto& bc = AddOpcode<B>();
        bc.arg<B::source_register>() = in_memory_indices;
        bc.arg<B::update_register>() = new_reg;
        bc.arg<B::stride>() = plan_.init.output_per_row;
        storage_indices_register = new_reg;
      }

      for (auto [col, offset] : null_cols) {
        const auto& c = columns_[col];
        switch (c.spec.nullability.index()) {
          case types::Nullability::GetTypeIndex<types::SparseNull>(): {
            using B = bytecode::StrideSparseNull;
            auto reg = PrefixPopcountRegisterFor(col);
            auto& bc = AddOpcode<bytecode::StrideSparseNull>();
            bc.arg<B::read_register>() = storage_indices_register;
            bc.arg<B::popcount_register>() = {reg};
            bc.arg<B::col>() = col;
            bc.arg<B::offset>() = offset;
            bc.arg<B::stride>() = plan_.init.output_per_row;
            break;
          }
          case types::Nullability::GetTypeIndex<types::DenseNull>(): {
            using B = bytecode::StrideDenseNull;
            auto& bc = AddOpcode<bytecode::StrideDenseNull>();
            bc.arg<B::read_register>() = storage_indices_register;
            bc.arg<B::col>() = col;
            bc.arg<B::offset>() = offset;
            bc.arg<B::stride>() = plan_.init.output_per_row;
            break;
          }
          case types::Nullability::GetTypeIndex<types::NonNull>():
          default:
            PERFETTO_FATAL("Unreachable");
        }
      }
    } else {
      PERFETTO_CHECK(null_cols.empty());
      storage_indices_register = in_memory_indices;
    }
    plan_.init.memory_init = allocator_.Build();
    plan_.init.output_register = storage_indices_register;
  }

  QueryPlan Build() && { return std::move(plan_); }

 private:
  using IndicesReg =
      std::variant<reg::RwHandle<Range>, reg::RwHandle<Memory::Region>>;
  struct ColumnState {
    std::optional<reg::RwHandle<PrefixPopcount>> prefix_popcount;
  };

  void NonStringConstraint(
      const FilterSpec& c,
      const types::NonStringContent& type,
      const types::NonStringOp& op,
      const reg::ReadHandle<CoercedResult>& coerced_result) {
    auto [source, alloc] = MaybeAddOverlayTranslation(c);
    {
      using B = bytecode::NonStringFilterBase;
      B& bc =
          AddOpcode<B>(bytecode::Index<bytecode::NonStringFilter>(type, op));
      bc.arg<B::col>() = c.column_index;
      bc.arg<B::val_register>() = coerced_result;
      bc.arg<B::source_register>() = source;
      bc.arg<B::update_register>() = EnsureIndicesAreInMemory();
    }
  }

  bool TrySortedConstraint(const FilterSpec& fs,
                           const types::Content& type,
                           const types::NonNullOp& op,
                           const reg::RwHandle<CoercedResult>& coerced_result) {
    const auto& col = columns_[fs.column_index];
    const auto& n = col.spec.nullability;
    const auto& c = col.spec.content;
    const auto& ss = col.spec.sort_state;
    if (!n.Is<types::NonNull>()) {
      return false;
    }
    auto range_op = op.TryDowncast<types::RangeOp>();
    if (!range_op) {
      return false;
    }

    // We should have ordered the constraints such that we only reach this
    // point with range.
    PERFETTO_CHECK(std::holds_alternative<reg::RwHandle<Range>>(indices_reg_));
    const auto& reg = unchecked_get<reg::RwHandle<Range>>(indices_reg_);

    if (c.Is<types::Uint32>() && ss.Is<types::SetIdSorted>() &&
        op.Is<types::Eq>()) {
      using B = bytecode::Uint32SetIdSortedEq;
      auto& bc = AddOpcode<B>();
      bc.arg<B::val_register>() = coerced_result;
      bc.arg<B::update_register>() = reg;
      return true;
    }
    const auto& [bound, erlbub] = GetSortedFilterArgs(*range_op);
    {
      using B = bytecode::SortedFilterBase;
      auto& bc =
          AddOpcode<B>(bytecode::Index<bytecode::SortedFilter>(type, erlbub));
      bc.arg<B::val_register>() = coerced_result;
      bc.arg<B::update_register>() = reg;
      bc.arg<B::write_result_to>() = bound;
    }
    return true;
  }

  void StringConstraint(const FilterSpec& c,
                        const types::StringOp& op,
                        const reg::ReadHandle<CoercedResult>& coerced_result) {
    auto [source, alloc] = MaybeAddOverlayTranslation(c);
    {
      using B = bytecode::StringFilterBase;
      B& bc = AddOpcode<B>(bytecode::Index<bytecode::StringFilter>(op));
      bc.arg<B::col>() = c.column_index;
      bc.arg<B::val_register>() = coerced_result;
      bc.arg<B::source_register>() = source;
      bc.arg<B::update_register>() = EnsureIndicesAreInMemory();
    }
  }

  std::pair<reg::RwHandle<Memory::Region>,
            std::optional<Memory::Allocator::Allocation>>
  MaybeAddOverlayTranslation(const FilterSpec& c) {
    reg::RwHandle<Memory::Region> main = EnsureIndicesAreInMemory();
    const auto& col = columns_[c.column_index];
    switch (col.spec.nullability.index()) {
      case types::Nullability::GetTypeIndex<types::SparseNull>(): {
        auto scratch = allocator_.Alloc(max_row_count_);
        reg::RwHandle<Memory::Region> scratch_reg{register_count_++};
        {
          using B = bytecode::NullFilter<types::IsNotNull>;
          bytecode::NullFilterBase& bc = AddOpcode<B>();
          bc.arg<B::col>() = c.column_index;
          bc.arg<B::update_register>() = main;
        }
        auto popcount = PrefixPopcountRegisterFor(c.column_index);
        {
          using B = bytecode::RegionFromOffsets;
          auto& bc = AddOpcode<B>();
          bc.arg<B::start>() = scratch.b();
          bc.arg<B::end>() = scratch.e();
          bc.arg<B::dest_register>() = scratch_reg;
        }
        {
          using B = bytecode::SparseNull;
          auto& bc = AddOpcode<bytecode::SparseNull>();
          bc.arg<B::col>() = c.column_index;
          bc.arg<B::popcount_register>() = popcount;
          bc.arg<B::source_register>() = main;
          bc.arg<B::dest_register>() = scratch_reg;
        }
        return std::make_pair(scratch_reg, scratch);
      }
      case types::Nullability::GetTypeIndex<types::DenseNull>(): {
        using B = bytecode::NullFilter<types::IsNotNull>;
        bytecode::NullFilterBase& bc = AddOpcode<B>();
        bc.arg<B::col>() = c.column_index;
        bc.arg<B::update_register>() = main;
        return std::make_pair(main, std::nullopt);
      }
      case types::Nullability::GetTypeIndex<types::NonNull>():
        return std::make_pair(main, std::nullopt);
      default:
        PERFETTO_FATAL("Unreachable");
    }
  }

  void NullConstraint(const types::NullOp& op, FilterSpec& c) {
    // Even if we don't need this to filter null/non-null, we add it so that
    // the caller knows that we are able to handle it.
    // TODO(lalitm): figure out a better way to do this to avoid the overhead
    // of the extra value translation in Filter.
    c.value_index = plan_.init.filter_value_count++;
    switch (columns_[c.column_index].spec.nullability.index()) {
      case types::Nullability::GetTypeIndex<types::SparseNull>():
      case types::Nullability::GetTypeIndex<types::DenseNull>(): {
        using B = bytecode::NullFilterBase;
        B& bc = AddOpcode<B>(bytecode::Index<bytecode::NullFilter>(op));
        bc.arg<B::col>() = c.column_index;
        bc.arg<B::update_register>() = EnsureIndicesAreInMemory();
        break;
      }
      case types::Nullability::GetTypeIndex<types::NonNull>():
        if (op.Is<types::IsNull>()) {
          return SetGuaranteedToBeEmpty();
        }
        return;
      default:
        PERFETTO_FATAL("Unreachable");
    }
  }

  PERFETTO_NO_INLINE reg::RwHandle<Memory::Region> EnsureIndicesAreInMemory() {
    using R = reg::RwHandle<Memory::Region>;
    if (PERFETTO_LIKELY(std::holds_alternative<R>(indices_reg_))) {
      return unchecked_get<R>(indices_reg_);
    }
    auto range_reg = unchecked_get<reg::RwHandle<Range>>(indices_reg_);
    auto memory_reg = R{register_count_++};
    indices_allocation_ = allocator_.Alloc(max_row_count_);
    {
      using B = bytecode::RegionFromOffsets;
      auto& bc = AddOpcode<B>();
      bc.arg<B::start>() = indices_allocation_->b();
      bc.arg<B::end>() = indices_allocation_->e();
      bc.arg<B::dest_register>() = memory_reg;
    }
    {
      using B = bytecode::Iota;
      auto& bc = AddOpcode<B>();
      bc.arg<B::source_register>() = range_reg;
      bc.arg<B::update_register>() = memory_reg;
    }
    indices_reg_ = memory_reg;
    return memory_reg;
  }

  reg::ReadHandle<PrefixPopcount> PrefixPopcountRegisterFor(uint32_t col) {
    auto& reg = column_states_[col].prefix_popcount;
    if (!reg) {
      reg = reg::RwHandle<PrefixPopcount>{register_count_++};
      {
        using B = bytecode::PrefixPopcount;
        auto& bc = AddOpcode<bytecode::PrefixPopcount>();
        bc.arg<B::col>() = col;
        bc.arg<B::dest_register>() = *reg;
      }
    }
    return *reg;
  }

  template <typename T>
  T& AddOpcode() {
    return AddOpcode<T>(bytecode::Index<T>());
  }

  template <typename T>
  T& AddOpcode(uint32_t option) {
    plan_.bytecode.emplace_back();
    plan_.bytecode.back().option = option;
    return reinterpret_cast<T&>(plan_.bytecode.back());
  }

  void SetGuaranteedToBeEmpty() {
    max_row_count_ = 0;

    using B = bytecode::SetRegionSizeToZero;
    auto& bc = AddOpcode<B>();
    bc.arg<B::update_register>() = EnsureIndicesAreInMemory();
  }

  uint32_t max_row_count_ = 0;
  const std::vector<Column>& columns_;
  QueryPlan plan_;
  std::vector<ColumnState> column_states_;

  uint32_t register_count_ = 0;
  IndicesReg indices_reg_;
  std::optional<Memory::Allocator::Allocation> indices_allocation_;
  Memory::Allocator allocator_;
};

}  // namespace

}  // namespace impl

Dataframe::Dataframe(const std::vector<ColumnSpec>& columns,
                     const StringPool* string_pool)
    : string_pool_(string_pool) {
  for (const auto& c : columns) {
    columns_.emplace_back(impl::Column{
        c,
        impl::MakeStorage(c),
        impl::MakeOverlay(c),
    });
  }
}

std::optional<QueryPlan> Dataframe::PlanQuery(std::vector<FilterSpec>& specs,
                                              uint64_t cols_used) {
  if (specs.size() >= 16) {
    return std::nullopt;
  }
  impl::QueryPlanBuilder builder(row_count_, columns_);
  builder.Filter(specs);
  builder.Output(cols_used);
  return QueryPlan(std::move(builder).Build());
}

}  // namespace perfetto::trace_processor::dataframe
