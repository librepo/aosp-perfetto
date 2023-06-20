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

#include "src/trace_processor/sqlite/tagged_sql.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_utils.h"

namespace perfetto {
namespace trace_processor {

TaggedSql::TaggedSql(std::string sql,
                     std::string name,
                     uint32_t line,
                     uint32_t col)
    : sql_(std::move(sql)), name_(std::move(name)), line_(line), col_(col) {}

TaggedSql TaggedSql::FromExecuteQuery(std::string sql) {
  return TaggedSql(std::move(sql), "File \"stdin\"", 1, 1);
}

TaggedSql TaggedSql::FromFunction(std::string sql, const std::string& name) {
  return TaggedSql(std::move(sql), "Function \"" + name + "\"", 1, 1);
}

TaggedSql TaggedSql::FromMetricFile(std::string sql, const std::string& name) {
  return TaggedSql(std::move(sql), "Metric file \"" + name + "\"", 1, 1);
}

TaggedSql TaggedSql::Substr(uint32_t offset) {
  if (offset == 0) {
    return TaggedSql(sql_, name_, line_, col_);
  }

  const char* new_start = sql_.c_str() + offset;
  uint32_t nl =
      static_cast<uint32_t>(std::count(sql_.c_str(), new_start, '\n'));
  size_t last_nl = std::string_view(sql_).find_last_of('\n', offset - 1);
  PERFETTO_DCHECK((nl == 0) == (last_nl == std::string_view::npos));

  uint32_t c = last_nl == std::string_view::npos
                   ? col_ + offset
                   : static_cast<uint32_t>(
                         std::distance(sql_.c_str() + last_nl, new_start));
  return TaggedSql(new_start, name_, line_ + nl, c);
}

std::string TaggedSql::AsErrorSnippet(std::optional<uint32_t> offset) const {
  size_t start_idx;
  size_t end_idx;
  size_t caret_pos;

  std::string sql(sql_);
  if (offset) {
    size_t prev_nl = sql.rfind('\n', *offset);
    size_t next_nl = sql.find('\n', *offset);

    start_idx = *offset - std::min<size_t>(32ul, *offset);
    end_idx = std::min<size_t>(*offset + 32u, sql.size());

    if (prev_nl != std::string::npos) {
      start_idx = std::max(prev_nl + 1, start_idx);
    }
    if (next_nl != std::string::npos) {
      end_idx = std::min(next_nl, end_idx);
    }
    caret_pos = *offset - start_idx;
  } else {
    size_t new_line = sql.find('\n');
    start_idx = 0;
    end_idx = std::min<size_t>(64u, sql.size());
    if (new_line != std::string::npos) {
      end_idx = std::min<size_t>(new_line, end_idx);
    }
    caret_pos = 0;
  }

  std::string sql_segment = sql.substr(start_idx, end_idx - start_idx);
  std::string caret = std::string(caret_pos, ' ') + "^";
  return base::StackString<1024>("  %s line %u col %u\n    %s\n    %s\n",
                                 name_.c_str(), line_, col_,
                                 sql_segment.c_str(), caret.c_str())
      .ToStdString();
}

}  // namespace trace_processor
}  // namespace perfetto
