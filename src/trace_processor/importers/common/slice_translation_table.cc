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

#include "src/trace_processor/importers/common/slice_translation_table.h"

namespace perfetto {
namespace trace_processor {

StringId SliceTranslationTable::TranslateName(StringId raw_name) const {
  const auto mapped_name = raw_to_deobfuscated_name_.Find(raw_name);
  if (mapped_name != nullptr) {
    return *mapped_name;
  }
  return raw_name;
}

}  // namespace trace_processor
}  // namespace perfetto
