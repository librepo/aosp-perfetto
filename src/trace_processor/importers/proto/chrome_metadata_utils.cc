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

#include "src/trace_processor/importers/proto/chrome_metadata_utils.h"

namespace perfetto {
namespace trace_processor {

base::StringWriter GetChromeMetadataGenerator(uint32_t metadata_index) {
  char buffer[2048];
  base::StringWriter writer(buffer, sizeof(buffer));
  writer.AppendString("cr-");
  // If we have data from multiple Chrome instances, append a suffix
  // to differentiate them.
  if (metadata_index > 1) {
    writer.AppendUnsignedInt(metadata_index);
    writer.AppendChar('-');
  }
  return writer;
}

}  // namespace trace_processor
}  // namespace perfetto
