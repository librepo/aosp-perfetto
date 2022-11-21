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

#ifndef SRC_TRACE_PROCESSOR_UTIL_SQL_MODULES_H_
#define SRC_TRACE_PROCESSOR_UTIL_SQL_MODULES_H_

#include <string>
#include <unordered_map>

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/stdlib/amalgamated_stdlib.h"

namespace perfetto {
namespace trace_processor {
namespace sql_modules {

using ModulesWithName =
    std::unordered_map<std::string,
                       std::unordered_map<std::string, std::string>>;

struct LibFile {
  std::string sql;
  bool imported;
};

struct Module {
  base::FlatHashMap<std::string, LibFile> name_to_file;
};

inline std::string ReplaceSlashWithDot(std::string str) {
  size_t found = str.find('/');
  while (found != std::string::npos) {
    str.replace(found, 1, ".");
    found = str.find('/');
  }
  return str;
}

inline std::string GetImportKey(std::string path) {
  base::StringView path_view(path);
  auto path_no_extension = path_view.substr(0, path_view.rfind('.'));
  return ReplaceSlashWithDot(path_no_extension.ToStdString());
}

inline std::string GetModuleName(std::string str) {
  PERFETTO_ELOG("Module name in GetModuleName: %s", str.c_str());
  size_t found = str.find('.');
  if (found == std::string::npos) {
    return "";
  }
  return str.substr(0, found);
}

inline ModulesWithName GetStdlibModules() {
  ModulesWithName modules;
  for (const auto& file_to_sql : stdlib::kFileToSql) {
    std::string import_key = GetImportKey(file_to_sql.path);
    std::string module = GetModuleName(import_key);
    PERFETTO_ELOG("Module name in GetStdlibModules: %s", module.c_str());
    if (modules.find(module) == modules.end()) {
      modules.insert({module, {}});
    }
    modules[module].insert({import_key, file_to_sql.sql});
  }
  return modules;
}

}  // namespace sql_modules
}  // namespace trace_processor
}  // namespace perfetto
#endif  // SRC_TRACE_PROCESSOR_UTIL_SQL_MODULES_H_
