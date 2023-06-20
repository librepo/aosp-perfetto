/*
 * Copyright (C) 2018 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_SQLITE_TAGGED_SQL_H_
#define SRC_TRACE_PROCESSOR_SQLITE_TAGGED_SQL_H_

#include <optional>
#include <string>
#include <string_view>
#include <tuple>

namespace perfetto {
namespace trace_processor {

// An SQL string which retains knowledge of the source of the SQL (i.e. stdlib
// module, ExecuteQuery etc).
//
// The reason this class exists is to allow much better error messages as we
// can not only render of the snippet of SQL which is failing but also point
// to the correct line number in the context of the whole SQL file.
class TaggedSql {
 public:
  static TaggedSql FromExecuteQuery(std::string sql);
  static TaggedSql FromMetricFile(std::string sql,
                                  const std::string& metric_file);
  static TaggedSql FromStdlibModule(std::string sql, const std::string& module);
  static TaggedSql FromFunction(std::string sql, const std::string& function);

  TaggedSql Substr(uint32_t offset);

  const std::string& sql() const { return sql_; }

  bool operator==(const TaggedSql& other) const {
    return std::tie(sql_, line_, col_) ==
           std::tie(other.sql_, other.line_, other.col_);
  }

  std::string AsErrorSnippet(std::optional<uint32_t>) const;

 private:
  TaggedSql(std::string sql, std::string name, uint32_t line, uint32_t col);

  std::string sql_;
  std::string name_;
  uint32_t line_ = 1;
  uint32_t col_ = 1;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SQLITE_TAGGED_SQL_H_
