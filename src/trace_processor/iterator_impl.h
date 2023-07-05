/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_ITERATOR_IMPL_H_
#define SRC_TRACE_PROCESSOR_ITERATOR_IMPL_H_

#include <sqlite3.h>

#include <memory>
#include <optional>
#include <vector>

#include "perfetto/base/build_config.h"
#include "perfetto/base/export.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/iterator.h"
#include "perfetto/trace_processor/status.h"
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)
#include "src/trace_processor/sqlite/perfetto_sql_engine.h"
=======
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_engine.h"
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
#include "src/trace_processor/sqlite/scoped_db.h"
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)
=======
#include "src/trace_processor/sqlite/sqlite_engine.h"
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
#include "src/trace_processor/sqlite/sqlite_utils.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorImpl;

class IteratorImpl {
 public:
  IteratorImpl(TraceProcessorImpl* impl,
               base::StatusOr<PerfettoSqlEngine::ExecutionResult>,
               uint32_t sql_stats_row);
  ~IteratorImpl();

  IteratorImpl(IteratorImpl&) noexcept = delete;
  IteratorImpl& operator=(IteratorImpl&) = delete;

  IteratorImpl(IteratorImpl&&) noexcept = default;
  IteratorImpl& operator=(IteratorImpl&&) = default;

  // Methods called by the base Iterator class.
  bool Next() {
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)
=======
    // In the past, we used to call sqlite3_step for the first time in this
    // function which 1:1 matched Next calls to sqlite3_step calls. However,
    // with the introduction of multi-statement support, we tokenize the
    // queries and so we need to *not* call step the first time Next is
    // called.
    //
    // Aside: if we could, we would change the API to match the new setup
    // (i.e. implement operator bool, make Next return nothing similar to C++
    // iterators); however, too many clients depend on the current behavior so
    // we have to keep the API as is.
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
    if (!called_next_) {
      // Delegate to the cc file to prevent trace_storage.h include in this
      // file.
      RecordFirstNextInSqlStats();
      called_next_ = true;
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)

      // In the past, we used to call sqlite3_step for the first time in this
      // function which 1:1 matched Next calls to sqlite3_step calls. However,
      // with the introduction of multi-statement support, we call
      // sqlite3_step when tokenizing the queries and so we need to *not* call
      // step the first time Next is called.
      //
      // Aside: if we could, we would change the API to match the new setup
      // (i.e. implement operator bool, make Next return nothing similar to C++
      // iterators); however, too many clients depend on the current behavior so
      // we have to keep the API as is.
      return result_.ok() && !sqlite_utils::IsStmtDone(*result_->stmt);
=======
      return result_.ok() && !result_->stmt.IsDone();
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
    }
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)

    if (!result_.ok())
      return false;

    int ret = sqlite3_step(*result_->stmt);
    if (PERFETTO_UNLIKELY(ret != SQLITE_ROW && ret != SQLITE_DONE)) {
      result_ =
          base::ErrStatus("%s", sqlite_utils::FormatErrorMessage(
                                    result_->stmt.get(), std::nullopt,
                                    sqlite3_db_handle(result_->stmt.get()), ret)
                                    .c_message());
=======
    if (!result_.ok()) {
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
      return false;
    }

    bool has_more = result_->stmt.Step();
    if (!result_->stmt.status().ok()) {
      PERFETTO_DCHECK(!has_more);
      result_ = result_->stmt.status();
    }
    return has_more;
  }

  SqlValue Get(uint32_t col) const {
    PERFETTO_DCHECK(result_.ok());

    auto column = static_cast<int>(col);
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)
    auto col_type = sqlite3_column_type(*result_->stmt, column);
=======
    sqlite3_stmt* stmt = result_->stmt.sqlite_stmt();
    auto col_type = sqlite3_column_type(stmt, column);
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
    SqlValue value;
    switch (col_type) {
      case SQLITE_INTEGER:
        value.type = SqlValue::kLong;
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)
        value.long_value = sqlite3_column_int64(*result_->stmt, column);
=======
        value.long_value = sqlite3_column_int64(stmt, column);
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
        break;
      case SQLITE_TEXT:
        value.type = SqlValue::kString;
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)
        value.string_value = reinterpret_cast<const char*>(
            sqlite3_column_text(*result_->stmt, column));
=======
        value.string_value =
            reinterpret_cast<const char*>(sqlite3_column_text(stmt, column));
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
        break;
      case SQLITE_FLOAT:
        value.type = SqlValue::kDouble;
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)
        value.double_value = sqlite3_column_double(*result_->stmt, column);
=======
        value.double_value = sqlite3_column_double(stmt, column);
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
        break;
      case SQLITE_BLOB:
        value.type = SqlValue::kBytes;
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)
        value.bytes_value = sqlite3_column_blob(*result_->stmt, column);
=======
        value.bytes_value = sqlite3_column_blob(stmt, column);
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
        value.bytes_count =
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)
            static_cast<size_t>(sqlite3_column_bytes(*result_->stmt, column));
=======
            static_cast<size_t>(sqlite3_column_bytes(stmt, column));
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
        break;
      case SQLITE_NULL:
        value.type = SqlValue::kNull;
        break;
    }
    return value;
  }

  std::string GetColumnName(uint32_t col) const {
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)
    return result_.ok() && result_->stmt
               ? sqlite3_column_name(*result_->stmt, static_cast<int>(col))
               : "";
=======
    return result_.ok() ? sqlite3_column_name(result_->stmt.sqlite_stmt(),
                                              static_cast<int>(col))
                        : "";
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
  }

  base::Status Status() const { return result_.status(); }

  uint32_t ColumnCount() const {
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)
    return result_.ok() ? result_->column_count : 0;
  }

  uint32_t StatementCount() const {
    return result_.ok() ? result_->statement_count : 0;
  }

  uint32_t StatementCountWithOutput() const {
    return result_.ok() ? result_->statement_count_with_output : 0;
=======
    return result_.ok() ? result_->stats.column_count : 0;
  }

  uint32_t StatementCount() const {
    return result_.ok() ? result_->stats.statement_count : 0;
  }

  uint32_t StatementCountWithOutput() const {
    return result_.ok() ? result_->stats.statement_count_with_output : 0;
  }

  std::string LastStatementSql() const {
    return result_.ok() ? result_->stmt.sql() : "";
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
  }

 private:
  // Dummy function to pass to ScopedResource.
  static int DummyClose(TraceProcessorImpl*) { return 0; }

  // Iterators hold onto an instance of TraceProcessor to track when the query
  // ends in the sql stats table. As iterators are movable, we need to null out
  // the TraceProcessor in the moved out iterator to avoid double recording
  // query ends. We could manually define a move constructor instead, but given
  // the error prone nature of keeping functions up to date, this seems like a
  // nicer approach.
  using ScopedTraceProcessor =
      base::ScopedResource<TraceProcessorImpl*, &DummyClose, nullptr>;

  void RecordFirstNextInSqlStats();

  ScopedTraceProcessor trace_processor_;
  base::StatusOr<PerfettoSqlEngine::ExecutionResult> result_;
<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)

=======
>>>>>>> BRANCH (45332e ui: Support deeplink queries)
  uint32_t sql_stats_row_ = 0;
  bool called_next_ = false;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_ITERATOR_IMPL_H_
