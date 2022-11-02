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

#ifndef SRC_TRACE_PROCESSOR_STDLIB_UTILS_H_
#define SRC_TRACE_PROCESSOR_STDLIB_UTILS_H_

#include <string>

#include "perfetto/ext/base/flat_hash_map.h"
#include "src/trace_processor/stdlib/android/amalgamated_stdlib.h"

namespace perfetto {
namespace trace_processor {

struct LibFile {
  std::string sql;
  bool imported;
};

inline base::FlatHashMap<std::string, LibFile> SetupStdLib() {
  base::FlatHashMap<std::string, LibFile> lib_files;
  for (const auto& file_to_sql : stdlib::kFileToSql) {
    lib_files.Insert(file_to_sql.path, {file_to_sql.sql, false});
  }
  return lib_files;
}

}  // namespace trace_processor
}  // namespace perfetto
#endif  // SRC_TRACE_PROCESSOR_STDLIB_UTILS_H_
