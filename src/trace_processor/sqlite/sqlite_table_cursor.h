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

#ifndef SRC_TRACE_PROCESSOR_SQLITE_SQLITE_TABLE_CURSOR_H_
#define SRC_TRACE_PROCESSOR_SQLITE_SQLITE_TABLE_CURSOR_H_

#include <cstdint>
#include <optional>

#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/table_cursor.h"
#include "src/trace_processor/sqlite/bindings/sqlite_result.h"

namespace perfetto::trace_processor {
namespace sqlite {

struct TableCursorVisitor : TableCursor<TableCursorVisitor>::Visitor {
  void Visit(StringPool::Id, const char* ptr) const {
    sqlite::result::StaticString(ctx, ptr);
  }
  void Visit(double res) const { sqlite::result::Double(ctx, res); }
  void Visit(int32_t res) const { sqlite::result::Long(ctx, res); }
  void Visit(uint32_t res) const { sqlite::result::Long(ctx, res); }
  void Visit(int64_t res) const { sqlite::result::Long(ctx, res); }
  void Visit(std::nullopt_t) const { sqlite::result::Null(ctx); }
  sqlite3_context* ctx;
};

}  // namespace sqlite

extern template class TableCursor<sqlite::TableCursorVisitor>;

namespace sqlite {
using TableCursor = trace_processor::TableCursor<TableCursorVisitor>;
}

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_SQLITE_SQLITE_TABLE_CURSOR_H_
