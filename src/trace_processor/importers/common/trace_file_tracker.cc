/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include "src/trace_processor/importers/common/trace_file_tracker.h"

#include <cstdint>
#include <optional>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/common/metadata_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/trace_type.h"

namespace perfetto::trace_processor {

void TraceFileTracker::EndFile(
    const tables::TraceFileTable::ConstRowReference& row) {
  PERFETTO_CHECK(!ancestors_.empty());
  PERFETTO_CHECK(ancestors_.back() == row.id());

  // First file (root)
  if (row.id().value == 0) {
    context_->metadata_tracker->SetMetadata(metadata::trace_size_bytes,
                                            Variadic::Integer(row.size()));
    context_->metadata_tracker->SetMetadata(metadata::trace_type,
                                            Variadic::String(row.trace_type()));
  }
  ancestors_.pop_back();
}

}  // namespace perfetto::trace_processor
