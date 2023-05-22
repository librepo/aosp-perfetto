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

#ifndef SRC_TRACE_PROCESSOR_DB_OVERLAYS_SELECTOR_OVERLAY_H_
#define SRC_TRACE_PROCESSOR_DB_OVERLAYS_SELECTOR_OVERLAY_H_

#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/db/overlays/storage_overlay.h"

namespace perfetto {
namespace trace_processor {
namespace overlays {

// Overlay responsible for operations related to column nullability.
class SelectorOverlay : public StorageOverlay {
 public:
  explicit SelectorOverlay(const BitVector* selector_bv)
      : selector_bv_(selector_bv) {}

  StorageRange MapToStorageRange(TableRange range) const override;
  TableBitVector MapToTableBitVector(StorageBitVector tbv) const override;

  BitVector IsStorageSearchRequired(
      OverlayOp op,
      const TableIndexVector& indices) const override;
  StorageIndexVector MapToStorageIndexVector(
      TableIndexVector index_vector) const override;
  BitVector IndexSearch(OverlayOp op,
                        const TableIndexVector& indices) const override;

  CostEstimate EstimateCost(OverlayOp op) const override;

 private:
  const BitVector* selector_bv_ = nullptr;
};

}  // namespace overlays
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_OVERLAYS_SELECTOR_OVERLAY_H_
