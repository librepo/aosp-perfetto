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

#include "src/trace_processor/importers/bugreport/log_range.h"

namespace perfetto {
namespace trace_processor {

base::Optional<LogEntry> LogRange::Iterator::GetEntry() const {
  if (!*pos_) {
    return base::nullopt;
  }
  auto tag =
      pos_->Get(static_cast<uint32_t>(tables::AndroidLogTable::ColumnIndex::tag))
          .string_value;
  auto ts =
      pos_->Get(static_cast<uint32_t>(tables::AndroidLogTable::ColumnIndex::ts))
          .long_value;
  auto msg =
      pos_->Get(static_cast<uint32_t>(tables::AndroidLogTable::ColumnIndex::msg))
          .string_value;

  return base::Optional<LogEntry>{LogEntry{tag, ts, msg}};
}

}  // namespace trace_processor
}  // namespace perfetto
