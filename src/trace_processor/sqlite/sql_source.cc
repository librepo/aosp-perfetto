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

#include "src/trace_processor/sqlite/sql_source.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/sys_types.h"

namespace perfetto {
namespace trace_processor {

namespace {

std::pair<uint32_t, uint32_t> GetLineAndColumnForOffset(const std::string& sql,
                                                        uint32_t line,
                                                        uint32_t column,
                                                        uint32_t offset) {
  if (offset == 0) {
    return std::make_pair(line, column);
  }

  const char* new_start = sql.c_str() + offset;
  size_t prev_nl = sql.rfind('\n', offset - 1);
  ssize_t nl_count = std::count(sql.c_str(), new_start, '\n');
  PERFETTO_DCHECK((nl_count == 0) == (prev_nl == std::string_view::npos));

  if (prev_nl == std::string::npos) {
    return std::make_pair(line + static_cast<uint32_t>(nl_count),
                          column + static_cast<uint32_t>(offset));
  }

  ssize_t new_column = std::distance(sql.c_str() + prev_nl, new_start);
  return std::make_pair(line + static_cast<uint32_t>(nl_count),
                        static_cast<uint32_t>(new_column));
}

}  // namespace

SqlSource::SqlSource(std::string sql,
                     std::string name,
                     bool include_traceback_header)
    : expanded_sql_(sql) {
  root_.name = std::move(name);
  root_.sql = std::move(sql);
  root_.include_traceback_header = include_traceback_header;
}

SqlSource SqlSource::FromExecuteQuery(std::string sql) {
  return SqlSource(std::move(sql), "File \"stdin\"", true);
}

SqlSource SqlSource::FromMetric(std::string sql, const std::string& name) {
  return SqlSource(std::move(sql), "Metric \"" + name + "\"", true);
}

SqlSource SqlSource::FromFunction(std::string sql, const std::string& name) {
  return SqlSource(std::move(sql), "Function \"" + name + "\"", false);
}

SqlSource SqlSource::FromMetricFile(std::string sql, const std::string& name) {
  return SqlSource(std::move(sql), "Metric file \"" + name + "\"", false);
}

SqlSource SqlSource::FromModuleImport(std::string sql,
                                      const std::string& module) {
  return SqlSource(std::move(sql), "Module import \"" + module + "\"", false);
}

SqlSource SqlSource::FromSpanJoin(std::string sql, const std::string& name) {
  return SqlSource(std::move(sql), "Span Join Table \"" + name + "\"", false);
}

SqlSource SqlSource::FromInternalSql(SqlSource user, std::string internal_sql) {
  PERFETTO_CHECK(user.children_.empty());

  uint32_t size = static_cast<uint32_t>(user.expanded_sql_.size());
  SqlSource::ReplacementBuilder builder(std::move(user));
  builder.Replace(0, size,
                  SqlSource(std::move(internal_sql), "Internal SQL", false));
  return std::move(builder).Build();
}

SqlSource SqlSource::Substr(uint32_t offset, uint32_t len) const {
  // We only support substr on unexpanded frames.
  PERFETTO_CHECK(children_.empty());

  SqlSource source;
  source.expanded_sql_ = expanded_sql_.substr(offset, len);
  source.root_ = root_.Substr(offset, len);
  return source;
}

std::string SqlSource::AsTraceback(std::optional<uint32_t> opt_offset) const {
  uint32_t offset = opt_offset.value_or(0);
  for (const auto& child : children_) {
    if (child.offset <= offset && offset < child.offset + child.length) {
      return TracebackFromNode(child, offset - child.offset);
    }
  }
  std::string frame = root_.AsTracebackFrame(offset);
  return base::StackString<2048>("%s", frame.c_str()).ToStdString();
}

std::string SqlSource::TracebackFromNode(const ReplacementNode& node,
                                         uint32_t offset) const {
  PERFETTO_CHECK(offset < node.length);
  for (const auto& child : node.children) {
    if (child.offset <= offset && offset < child.offset + child.length) {
      return TracebackFromNode(child, offset - child.offset);
    }
  }
  std::string frame = node.frame.AsTracebackFrame(offset);
  return base::StackString<2048>("%s", frame.c_str()).ToStdString();
}

SqlSource::Frame SqlSource::Frame::Substr(uint32_t offset, uint32_t len) const {
  auto line_and_col = GetLineAndColumnForOffset(sql, line, col, offset);
  return Frame{name, sql.substr(offset, len), include_traceback_header,
               line_and_col.first, line_and_col.second};
}

std::string SqlSource::Frame::AsTracebackFrame(uint32_t offset) const {
  size_t start_idx = offset - std::min<size_t>(128ul, offset);
  if (offset > 0) {
    size_t prev_nl = sql.rfind('\n', offset - 1);
    if (prev_nl != std::string::npos) {
      start_idx = std::max(prev_nl + 1, start_idx);
    }
  }

  size_t end_idx = std::min<size_t>(offset + 128ul, sql.size());
  size_t next_nl = sql.find('\n', offset);
  if (next_nl != std::string::npos) {
    end_idx = std::min(next_nl, end_idx);
  }
  size_t caret_pos = offset - start_idx;

  std::string header;
  if (include_traceback_header) {
    header = "Traceback (most recent call last):\n";
  }

  auto line_and_col = GetLineAndColumnForOffset(sql, line, col, offset);
  std::string sql_segment = sql.substr(start_idx, end_idx - start_idx);
  std::string caret = std::string(caret_pos, ' ') + "^";
  base::StackString<1024> str("%s  %s line %u col %u\n    %s\n    %s\n",
                              header.c_str(), name.c_str(), line_and_col.first,
                              line_and_col.second, sql_segment.c_str(),
                              caret.c_str());
  return str.ToStdString();
}

SqlSource::ReplacementBuilder::ReplacementBuilder(SqlSource source) {}

}  // namespace trace_processor
}  // namespace perfetto
