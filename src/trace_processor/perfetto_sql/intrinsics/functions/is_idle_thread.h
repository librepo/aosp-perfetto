/*
 * Copyright (C) 2025 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_FUNCTIONS_IS_IDLE_THREAD_H_
#define SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_FUNCTIONS_IS_IDLE_THREAD_H_

#include <sqlite3.h>
#include "perfetto/base/status.h"
#include "perfetto/public/compiler.h"
#include "perfetto/trace_processor/basic_types.h"
#include "src/trace_processor/perfetto_sql/intrinsics/functions/sql_function.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {

struct IsIdleThread : public SqlFunction {
  struct Context {
    const TraceStorage* storage;
    std::vector<bool> query_cache;  // A cache of idle UniqueTids.
  };
  static base::Status Run(Context* context,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out,
                          Destructors& destructors);
};

base::Status IsIdleThread::Run(IsIdleThread::Context* context,
                               size_t argc,
                               sqlite3_value** argv,
                               SqlValue& out,
                               Destructors&) {
  if (PERFETTO_UNLIKELY(argc != 1)) {
    return base::ErrStatus("IS_IDLE_THREAD: 1 arg required");
  }

  // If the timestamp is null, just return null as the result.
  if (PERFETTO_UNLIKELY(sqlite3_value_type(argv[0]) == SQLITE_NULL)) {
    return base::OkStatus();
  }
  if (PERFETTO_UNLIKELY(sqlite3_value_type(argv[0]) != SQLITE_INTEGER)) {
    return base::ErrStatus(
        "IS_IDLE_THREAD: first argument should be an integer");
  }

  UniquePid upid = static_cast<UniquePid>(sqlite3_value_int(argv[0]));
  if (PERFETTO_UNLIKELY(context->query_cache.size() == 0)) {
    // Cache the result of `select utid from thread where is_idle = 1`.
    const auto& thread_table = context->storage->thread_table();

    Query q;
    q.constraints = {thread_table.is_idle().eq(1)};
    for (auto it = thread_table.FilterToIterator(q); it; ++it) {
      size_t idle_upid = static_cast<size_t>(it.upid().value());
      if (context->query_cache.size() < idle_upid + 1) {
        context->query_cache.resize(idle_upid + 1);
      }
      context->query_cache[idle_upid] = true;
    }
  }

  bool res = upid < context->query_cache.size() && context->query_cache[upid];
  out = SqlValue::Long(res);
  return base::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_FUNCTIONS_IS_IDLE_THREAD_H_
