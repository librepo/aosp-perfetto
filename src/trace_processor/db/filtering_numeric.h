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

#ifndef SRC_TRACE_PROCESSOR_DB_FILTERING_NUMERIC_H_
#define SRC_TRACE_PROCESSOR_DB_FILTERING_NUMERIC_H_

#include "src/trace_processor/db/column_storage.h"
#include "src/trace_processor/db/column_storage_overlay.h"
#include "src/trace_processor/db/filtering_core.h"
#include "src/trace_processor/db/filtering_linear.h"
#include "src/trace_processor/db/filtering_lookup.h"

namespace perfetto {
namespace trace_processor {
namespace filtering {
namespace numeric {

template <typename StoredType,
          typename T,
          ComparativeOp op,
          ColumnStorageOverlay::SelectorMode overlay_mode,
          ResultMode result_mode>
RowMap Filter(const ColumnStorage<StoredType>& storage,
              T value,
              const ColumnStorageOverlay& overlay,
              RowMap result) {
  constexpr uint32_t kSmallRangeLimit = 2048;
  if (result.size() < kSmallRangeLimit) {
    return lookup::Filter<StoredType, T, op, overlay_mode, result_mode>(
        storage, value, overlay, std::move(result));
  }
  return linear::Filter<StoredType, T, op, overlay_mode, result_mode>(
      storage, value, overlay, std::move(result));
}

template <typename StoredType,
          typename T,
          ComparativeOp op,
          ColumnStorageOverlay::SelectorMode overlay_mode>
RowMap FilterResultModeToTemplate(const ColumnStorage<StoredType>& storage,
                                  T value,
                                  const ColumnStorageOverlay& overlay,
                                  RowMap result) {
  switch (result.mode()) {
    case ResultMode::kRange:
      return Filter<StoredType, T, op, overlay_mode, kRange>(
          storage, value, overlay, std::move(result));
    case ResultMode::kBitVector:
      return Filter<StoredType, T, op, overlay_mode, kBitVector>(
          storage, value, overlay, std::move(result));
    case ResultMode::kIndexVector:
      return Filter<StoredType, T, op, overlay_mode, kIndexVector>(
          storage, value, overlay, std::move(result));
  }
}

template <typename StoredType, typename T, ComparativeOp op>
RowMap FilterOverlayModeToTemplate(const ColumnStorage<StoredType>& storage,
                                   T value,
                                   const ColumnStorageOverlay& overlay,
                                   RowMap result) {
  using SelectorMode = ColumnStorageOverlay::SelectorMode;
  switch (overlay.selector().mode()) {
    case SelectorMode::kRange:
      return FilterResultModeToTemplate<StoredType, T, op, kRange>(
          storage, value, overlay, std::move(result));
    case SelectorMode::kBitVector:
      return FilterResultModeToTemplate<StoredType, T, op, kBitVector>(
          storage, value, overlay, std::move(result));
    case SelectorMode::kIndexVector:
      return FilterResultModeToTemplate<StoredType, T, op, kIndexVector>(
          storage, value, overlay, std::move(result));
  }
}

#define PERFETTO_FILTER_OP_SWITCH(op)                                     \
  case FilterOp::op:                                                      \
    return FilterOverlayModeToTemplate<StoredType, T, ComparativeOp::op>( \
        storage, value, overlay, std::move(result))

template <typename StoredType, typename T>
RowMap FilterOpToTemplate(const ColumnStorage<StoredType>& storage,
                          T value,
                          FilterOp op,
                          const ColumnStorageOverlay& overlay,
                          RowMap result) {
  switch (op) {
    PERFETTO_FILTER_OP_SWITCH(kEq);
    PERFETTO_FILTER_OP_SWITCH(kLe);
    PERFETTO_FILTER_OP_SWITCH(kLt);
    PERFETTO_FILTER_OP_SWITCH(kGt);
    PERFETTO_FILTER_OP_SWITCH(kGe);
    PERFETTO_FILTER_OP_SWITCH(kNe);
    case FilterOp::kIsNull:
    case FilterOp::kIsNotNull:
      // TODO(b/235104800): move the null/non-null logic here.
      PERFETTO_FATAL("Currently not supported");
  }
}

#undef PERFETTO_FILTER_OP_SWITCH

}  // namespace numeric
}  // namespace filtering

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_FILTERING_NUMERIC_H_
