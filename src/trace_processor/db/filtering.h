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

#ifndef SRC_TRACE_PROCESSOR_DB_FILTERING_H_
#define SRC_TRACE_PROCESSOR_DB_FILTERING_H_

#include "src/trace_processor/db/column_storage.h"
#include "src/trace_processor/db/column_storage_overlay.h"
#include "src/trace_processor/db/filtering_numeric.h"

namespace perfetto {
namespace trace_processor {

// The main entrypoint into filtering numeric values.
template <typename StoredType, typename T>
RowMap FilterNumericTyped(const ColumnStorage<StoredType>& storage,
                          T value,
                          FilterOp op,
                          const ColumnStorageOverlay& overlay,
                          RowMap result) {
  return filtering::numeric::FilterOpToTemplate<StoredType, T>(
      storage, value, op, overlay, std::move(result));
}

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_FILTERING_H_
