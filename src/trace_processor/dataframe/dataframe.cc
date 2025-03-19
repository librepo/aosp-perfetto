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
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/small_vector.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/dataframe/containers.h"

namespace perfetto::trace_processor::dataframe {
namespace impl {

namespace {

struct QueryPlanBuilder {
 public:
  QueryPlanBuilder(uint32_t row_count, const std::vector<Column>& columns)
      : max_row_count_(row_count),
        columns_(columns),
        prefix_popcount_register_index_(columns.size()) {}

  void Filter(std::vector<Constraint>& constraints) {
    // TODO(lalitm): fix.
    // {
    //   using B = bytecode::InitRange;
    //   auto& ir = AddOpcode<B>();
    //   ir.arg<B::size>() = max_row_count_;
    //   ir.arg<B::dest_register>() = {MainIndicesRegister()};
    //   main_indices_type_ = kRange;
    // }
    std::sort(constraints.begin(), constraints.end(),
              [this](const Constraint& a, const Constraint& b) {
                const auto& a_col = columns_[a.column_index];
                const auto& b_col = columns_[b.column_index];
                return std::make_tuple(
                           a_col.schema.type != ColumnSchema::kId,
                           a_col.schema.sort_state != ColumnSchema::kSetId,
                           a_col.schema.sort_state != ColumnSchema::kSorted,
                           a_col.schema.nullability != ColumnSchema::kNonNull,
                           a.op != Constraint::Op::kEq, a.column_index) <
                       std::make_tuple(
                           b_col.schema.type != ColumnSchema::kId,
                           b_col.schema.sort_state != ColumnSchema::kSetId,
                           b_col.schema.sort_state != ColumnSchema::kSorted,
                           b_col.schema.nullability != ColumnSchema::kNonNull,
                           b.op != Constraint::Op::kEq, b.column_index);
              });

    for (Constraint& c : constraints) {
      const Column& col = columns_[c.column_index];
      switch (col.schema.type) {
        case ColumnSchema::kDouble:
          NumericConstraint<double>(c, plan_);
          break;
        case ColumnSchema::kUint32:
          NumericConstraint<uint32_t>(c, plan_);
          break;
        case ColumnSchema::kInt64:
          NumericConstraint<int64_t>(c, plan_);
          break;
        case ColumnSchema::kInt32:
          NumericConstraint<int32_t>(c, plan_);
          break;
        case ColumnSchema::kId:
          // TODO(lalitm): this is wrong. We need to have a separate opcode.
          // NumericConstraint<Storage::Id>(c, plan_);
          break;
        case ColumnSchema::kString:
          StringConstraint(c, plan_);
          break;
      }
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
      switch (col.schema.nullability) {
        case ColumnSchema::kSparseNull:
        case ColumnSchema::kDenseNull:
          null_cols.emplace_back(ColAndOffset{i, plan_.init.output_per_row});
          plan_.init.col_to_output_offset[i] = plan_.init.output_per_row++;
          break;
        case ColumnSchema::kNonNull:
          plan_.init.col_to_output_offset[i] = 0;
          break;
      }
    }
    {
      using B = bytecode::CopyAndFill;
      auto& bc = AddOpcode<bytecode::CopyAndFill>();
      bc.arg<B::source_register>() = {MainIndicesRegister()};
      bc.arg<B::dest_register>() = {MainIndicesRegister()};
      bc.arg<B::stride>() = plan_.init.output_per_row;
    }

    for (auto [col, offset] : null_cols) {
      const auto& c = columns_[col];
      switch (c.schema.nullability) {
        case ColumnSchema::kSparseNull: {
          using B = bytecode::StrideSparseNull;
          auto reg = PrefixPopcountRegisterFor(col);
          auto& bc = AddOpcode<bytecode::StrideSparseNull>();
          bc.arg<B::update_register>() = {MainIndicesRegister()};
          bc.arg<B::popcount_register>() = {reg};
          bc.arg<B::col>() = col;
          bc.arg<B::offset>() = offset;
          bc.arg<B::stride>() = plan_.init.output_per_row;
          break;
        }
        case ColumnSchema::kDenseNull: {
          using B = bytecode::StrideDenseNull;
          auto& bc = AddOpcode<bytecode::StrideDenseNull>();
          bc.arg<B::update_register>() = {MainIndicesRegister()};
          bc.arg<B::col>() = col;
          bc.arg<B::offset>() = offset;
          bc.arg<B::stride>() = plan_.init.output_per_row;
          break;
        }
        case ColumnSchema::kNonNull:
          PERFETTO_FATAL("Unreachable");
      }
    }

    PERFETTO_DCHECK(main_indices_register_.has_value());
    plan_.init.index_memory_size =
        max_row_count_ *
        std::max(
            plan_.init.output_per_row,
            static_cast<uint32_t>(main_indices_register_.has_value()) +
                static_cast<uint32_t>(scratch_indices_register_.has_value()));

    plan_.init.output_register = {MainIndicesRegister()};
  }

  QueryPlan Build() && { return std::move(plan_); }

 private:
  reg::Ref<reg::Indices> MaybeAddOverlayTranslation(const Constraint& c) {
    const auto& col = columns_[c.column_index];
    switch (col.schema.nullability) {
      case ColumnSchema::kSparseNull: {
        reg::Ref<reg::Indices> main = MainIndicesRegister();
        reg::Ref<reg::Indices> scratch = NewScratchIndicesRegister();
        {
          using B = bytecode::NullFilter<NullFilterOp::kIsNotNull>;
          bytecode::NullFilterBase& bc = AddOpcode<B>();
          bc.arg<B::col>() = c.column_index;
          bc.arg<B::source_register>() = {main};
          bc.arg<B::dest_register>() = {main};
        }
        reg::Ref<reg::PrefixPopcount> popcount =
            PrefixPopcountRegisterFor(c.column_index);
        {
          using B = bytecode::SparseNull;
          auto& bc = AddOpcode<bytecode::SparseNull>();
          bc.arg<B::col>() = c.column_index;
          bc.arg<B::popcount_register>() = {popcount};
          bc.arg<B::source_register>() = {MainIndicesRegister()};
          bc.arg<B::dest_register>() = {scratch};
        }
        return scratch;
      }
      case ColumnSchema::kDenseNull: {
        using B = bytecode::NullFilter<NullFilterOp::kIsNotNull>;
        reg::Ref<reg::Indices> main = MainIndicesRegister();
        bytecode::NullFilterBase& bc = AddOpcode<B>();
        bc.arg<B::col>() = c.column_index;
        bc.arg<B::source_register>() = {main};
        bc.arg<B::dest_register>() = {main};
        return main;
      }
      case ColumnSchema::kNonNull:
        return MainIndicesRegister();
    }
    PERFETTO_FATAL("Unreacahable");
  }

  template <typename T>
  void NumericConstraint(Constraint& c, QueryPlan& plan) {
    if (c.op == Constraint::Op::kIsNull) {
      return NullConstraint<NullFilterOp::kIsNull>(c, plan);
    }
    if (c.op == Constraint::Op::kIsNotNull) {
      return NullConstraint<NullFilterOp::kIsNotNull>(c, plan);
    }
    if (c.op == Constraint::Op::kGlob || c.op == Constraint::Op::kRegex) {
      using B = bytecode::ClearIndices;
      auto& bc = AddOpcode<bytecode::ClearIndices>();
      bc.arg<B::update_register>() = {MainIndicesRegister()};
      return;
    }
    reg::Ref<reg::Indices> source = MaybeAddOverlayTranslation(c);
    switch (c.op) {
      case Constraint::Op::kEq:
        return ProcessNumericFilterOp<T, NumericFilterOp::kEq>(c, plan, source);
      case Constraint::Op::kNe:
        return ProcessNumericFilterOp<T, NumericFilterOp::kNe>(c, plan, source);
      case Constraint::Op::kLt:
        return ProcessNumericFilterOp<T, NumericFilterOp::kLt>(c, plan, source);
      case Constraint::Op::kLe:
        return ProcessNumericFilterOp<T, NumericFilterOp::kLe>(c, plan, source);
      case Constraint::Op::kGt:
        return ProcessNumericFilterOp<T, NumericFilterOp::kGt>(c, plan, source);
      case Constraint::Op::kGe:
        return ProcessNumericFilterOp<T, NumericFilterOp::kGe>(c, plan, source);
      case Constraint::Op::kIsNull:
      case Constraint::Op::kIsNotNull:
      case Constraint::Op::kGlob:
      case Constraint::Op::kRegex:
        PERFETTO_FATAL("Unreachable");
    }
  }

  template <typename T, NumericFilterOp op>
  void ProcessNumericFilterOp(Constraint& c,
                              QueryPlan& plan,
                              reg::Ref<reg::Indices> source) {
    using B = bytecode::NumericFilter<T, op>;
    bytecode::NumericFilterBase& bc = AddOpcode<B>();
    bc.arg<B::col>() = c.column_index;
    bc.arg<B::cval_ref>() = {plan.init.constraint_value_count};
    bc.arg<B::source_register>() = {source};
    bc.arg<B::update_register>() = {MainIndicesRegister()};
    c.value_index = plan.init.constraint_value_count++;
  }

  void StringConstraint(Constraint& c, QueryPlan& plan) {
    if (c.op == Constraint::Op::kIsNull) {
      return NullConstraint<NullFilterOp::kIsNull>(c, plan);
    }
    if (c.op == Constraint::Op::kIsNotNull) {
      return NullConstraint<NullFilterOp::kIsNotNull>(c, plan);
    }
    reg::Ref<reg::Indices> source = MaybeAddOverlayTranslation(c);
    switch (c.op) {
      case Constraint::Op::kEq:
        ProcessStringFilterOp<StringFilterOp::kEq>(c, plan, source);
        break;
      case Constraint::Op::kNe:
        ProcessStringFilterOp<StringFilterOp::kNe>(c, plan, source);
        break;
      case Constraint::Op::kLt:
        ProcessStringFilterOp<StringFilterOp::kLt>(c, plan, source);
        break;
      case Constraint::Op::kLe:
        ProcessStringFilterOp<StringFilterOp::kLe>(c, plan, source);
        break;
      case Constraint::Op::kGt:
        ProcessStringFilterOp<StringFilterOp::kGt>(c, plan, source);
        break;
      case Constraint::Op::kGe:
        ProcessStringFilterOp<StringFilterOp::kGe>(c, plan, source);
        break;
      case Constraint::Op::kGlob:
        ProcessStringFilterOp<StringFilterOp::kGlob>(c, plan, source);
        break;
      case Constraint::Op::kRegex:
        ProcessStringFilterOp<StringFilterOp::kRegex>(c, plan, source);
        break;
      case Constraint::Op::kIsNull:
      case Constraint::Op::kIsNotNull:
        PERFETTO_FATAL("Unreachable");
    }
  }

  template <StringFilterOp op>
  void ProcessStringFilterOp(Constraint& c,
                             QueryPlan& plan,
                             reg::Ref<reg::Indices> source) {
    using B = bytecode::StringFilterBase;
    B& bc = AddOpcode<bytecode::StringFilter<op>>();
    bc.arg<B::col>() = c.column_index;
    bc.arg<B::cval_ref>() = {plan.init.constraint_value_count};
    bc.arg<B::source_register>() = {source};
    bc.arg<B::update_register>() = {MainIndicesRegister()};
    c.value_index = plan.init.constraint_value_count++;
  }

  template <NullFilterOp op>
  void NullConstraint(Constraint& c, QueryPlan& plan) {
    // Even if we don't need this to filter null/non-null, we add it so that the
    // caller knows that we are able to handle it.
    // TODO(lalitm): figure out a better way to do this to avoid the overhead
    // of the extra value translation in Filter.
    c.value_index = plan.init.constraint_value_count++;
    switch (columns_[c.column_index].schema.nullability) {
      case ColumnSchema::kSparseNull:
      case ColumnSchema::kDenseNull: {
        using B = bytecode::NullFilter<op>;
        bytecode::NullFilterBase& bc = AddOpcode<B>();
        bc.arg<B::col>() = c.column_index;
        bc.arg<B::source_register>() = {MainIndicesRegister()};
        bc.arg<B::dest_register>() = {MainIndicesRegister()};
        break;
      }
      case ColumnSchema::kNonNull:
        if constexpr (op == NullFilterOp::kIsNull) {
          using B = bytecode::ClearIndices;
          auto& bc = AddOpcode<bytecode::ClearIndices>();
          bc.arg<B::update_register>() = {MainIndicesRegister()};
          return;
        }
        return;
    }
  }

  reg::Ref<reg::PrefixPopcount> PrefixPopcountRegisterFor(uint32_t col) {
    std::optional<reg::Ref<reg::PrefixPopcount>>& reg =
        prefix_popcount_register_index_[col];
    if (!reg) {
      reg = reg::Ref<reg::PrefixPopcount>{register_count_++};
      using B = bytecode::PrefixPopcount;
      auto& bc = AddOpcode<bytecode::PrefixPopcount>();
      bc.arg<B::col>() = col;
      bc.arg<B::dest_register>() = {*reg};
    }
    return *reg;
  }

  reg::Ref<reg::Indices> MainIndicesRegister() {
    if (!main_indices_register_) {
      main_indices_register_ = reg::Ref<reg::Indices>{register_count_++};
    }
    return *main_indices_register_;
  }

  reg::Ref<reg::Indices> NewScratchIndicesRegister() {
    if (scratch_indices_register_) {
      using B = bytecode::ClearRegister;
      auto& bc = AddOpcode<bytecode::ClearRegister>();
      bc.arg<B::dest_register>() = {scratch_indices_register_->index};
    } else {
      scratch_indices_register_ = {register_count_++};
    }
    return *scratch_indices_register_;
  }

  template <typename T>
  T& AddOpcode() {
    plan_.bytecode.emplace_back();
    plan_.bytecode.back().option = static_cast<uint32_t>(
        base::variant_index<bytecode::BytecodeVariant, T>());
    return reinterpret_cast<T&>(plan_.bytecode.back());
  }

  uint32_t max_row_count_ = 0;
  const std::vector<Column>& columns_;
  QueryPlan plan_;
  std::vector<std::optional<reg::Ref<reg::PrefixPopcount>>>
      prefix_popcount_register_index_;
  std::optional<reg::Ref<reg::Indices>> main_indices_register_;
  // enum { kRange, kIndexVector } main_indices_type_;
  std::optional<reg::Ref<reg::Indices>> scratch_indices_register_;
  uint32_t register_count_ = 0;
};

Storage MakeStorage(const ColumnSchema& c) {
  switch (c.type) {
    case ColumnSchema::kId:
      return Storage::Id{};
    case ColumnSchema::kUint32:
      return Storage::Numeric<uint32_t>{};
    case ColumnSchema::kInt32:
      return Storage::Numeric<int32_t>{};
    case ColumnSchema::kInt64:
      return Storage::Numeric<int64_t>{};
    case ColumnSchema::kDouble:
      return Storage::Numeric<double>{};
    case ColumnSchema::kString:
      return Storage::String{};
  }
}

Overlay MakeOverlay(const ColumnSchema& c) {
  switch (c.nullability) {
    case ColumnSchema::kSparseNull:
      return Overlay::SparseNull{BitVector{}};
    case ColumnSchema::kDenseNull:
      return Overlay::DenseNull{BitVector{}};
    case ColumnSchema::kNonNull:
      return Overlay::None{};
  }
}

}  // namespace

}  // namespace impl

Dataframe::Dataframe(const std::vector<ColumnSchema>& columns,
                     const StringPool* string_pool)
    : string_pool_(string_pool) {
  for (const auto& c : columns) {
    columns_.emplace_back(
        impl::Column{c, c.name, impl::MakeStorage(c), impl::MakeOverlay(c)});
  }
}

std::optional<QueryPlan> Dataframe::PlanQuery(
    std::vector<Constraint>& constraints,
    uint64_t cols_used) {
  if (constraints.size() >= 16) {
    return std::nullopt;
  }
  impl::QueryPlanBuilder builder(row_count_, columns_);
  builder.Filter(constraints);
  builder.Output(cols_used);
  return QueryPlan(std::move(builder).Build());
}

}  // namespace perfetto::trace_processor::dataframe
