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

#ifndef SRC_TRACE_PROCESSOR_DB_OVERLAYS_STORAGE_OVERLAY_H_
#define SRC_TRACE_PROCESSOR_DB_OVERLAYS_STORAGE_OVERLAY_H_

#include <variant>
#include <vector>

#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/row_map.h"

namespace perfetto {
namespace trace_processor {
namespace column {

// Column overlay introduce separation between column storage (vector of data)
// and state (nullability, sorting) and actions (filtering, expanding, joining)
// done on the storage.
//
// TODO(lalitm): find better names and concepts here: up and down are just to
// confusing.
class StorageOverlay {
 public:
  struct TranslationCost {
    uint32_t translate_bounded_up_cost_per_row;
    uint32_t translate_indexed_cost_per_row;
  };

  virtual ~StorageOverlay();

  // Translates the "up" |range| to the equivalent "down" range.
  virtual RowMap::Range TranslateBoundedDown(RowMap::Range range) const = 0;

  // Translates the down |result| corresponding to the range |range| to the
  // equivalent "up" result.
  virtual void TranslateBoundedUp(RowMap::Range range,
                                  BitVector* result) const = 0;

  // Translates the "up" indices given by |down_translation| to equivalent
  // "down" indices, potentially removing and deduplicating rows and
  // filters/reorders |up_translation| to match.
  virtual void TranslateIndexed(
      std::vector<uint32_t>* down_translation,
      std::vector<uint32_t>* up_translation) const = 0;

  // Estimates the cost of the translation functions above.
  virtual TranslationCost EstimateTranslationCost() const = 0;
};

}  // namespace column
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_OVERLAYS_STORAGE_OVERLAY_H_
