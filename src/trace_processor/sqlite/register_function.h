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

#ifndef SRC_TRACE_PROCESSOR_SQLITE_REGISTER_FUNCTION_H_
#define SRC_TRACE_PROCESSOR_SQLITE_REGISTER_FUNCTION_H_

#include <sqlite3.h>
#include <cstddef>
#include <memory>
#include <set>

#include "perfetto/base/status.h"
#include "perfetto/trace_processor/basic_types.h"
#include "src/trace_processor/sqlite/scoped_db.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"

namespace perfetto {
namespace trace_processor {

struct SqlFunction {
  using Context = void;

  struct Destructors {
    sqlite3_destructor_type string_destructor = sqlite_utils::kSqliteTransient;
    sqlite3_destructor_type bytes_destructor = sqlite_utils::kSqliteTransient;
  };
  static constexpr bool kModifiesDestructors = false;

  static base::Status Run(Context* ctx,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out);

  // If |kModifiesDestructors| is set to true, a function with this prototype
  // should be defined instead of the prototype above.
  static base::Status Run(Context* ctx,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out,
                          Destructors&);

  //
  static base::Status Cleanup(Context*);
};

template <typename SqlFunction>
base::Status RegisterSqlFunction(sqlite3* db,
                                 const char* name,
                                 int argc,
                                 typename SqlFunction::Context* ctx,
                                 bool deterministic = true);

template <typename SqlFunction>
base::Status RegisterSqlFunction(
    sqlite3* db,
    const char* name,
    int argc,
    std::unique_ptr<typename SqlFunction::Context> ctx,
    bool deterministic = true);

}  // namespace trace_processor
}  // namespace perfetto

// The rest of this file is just implementation details which we need
// in the header file because it is templated code. We separate it out
// like this to keep the API people actually care about easy to read.

namespace perfetto {
namespace trace_processor {

namespace sqlite_internal {

template <typename SF, bool ModifiesDestructors = SF::kModifiesDestructors>
struct FunctionWrapper {};

template <typename SF>
struct FunctionWrapper<SF, true> {
  static base::Status Run(typename SF::Context* ctx,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& value,
                          SqlFunction::Destructors& destructors) {
    return SF::Run(ctx, argc, argv, value, destructors);
  }
};

template <typename SF>
struct FunctionWrapper<SF, false> {
  static base::Status Run(typename SF::Context* ctx,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& value,
                          SqlFunction::Destructors&) {
    return SF::Run(ctx, argc, argv, value);
  }
};

template <typename SF>
void WrapSqlFunction(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
  using Context = typename SF::Context;
  auto* ud = static_cast<Context*>(sqlite3_user_data(ctx));

  SqlValue value;
  SqlFunction::Destructors destructors;
  base::Status status = FunctionWrapper<SF>::Run(ud, static_cast<size_t>(argc),
                                                 argv, value, destructors);

  if (!status.ok()) {
    sqlite3_result_error(ctx, status.c_message(), -1);
    return;
  }
  sqlite_utils::ReportSqlValue(ctx, value, destructors.string_destructor,
                               destructors.bytes_destructor);

  status = SF::Cleanup(ud);
  if (!status.ok()) {
    sqlite3_result_error(ctx, status.c_message(), -1);
    return;
  }
}
}  // namespace sqlite_internal

template <typename SqlFunction>
base::Status RegisterSqlFunction(sqlite3* db,
                                 const char* name,
                                 int argc,
                                 typename SqlFunction::Context* ctx,
                                 bool deterministic) {
  int flags = SQLITE_UTF8 | (deterministic ? SQLITE_DETERMINISTIC : 0);
  int ret = sqlite3_create_function_v2(
      db, name, static_cast<int>(argc), flags, ctx,
      sqlite_internal::WrapSqlFunction<SqlFunction>, nullptr, nullptr, nullptr);
  if (ret != SQLITE_OK) {
    return base::ErrStatus("Unable to register function with name %s", name);
  }
  return base::OkStatus();
}

template <typename SqlFunction>
base::Status RegisterSqlFunction(
    sqlite3* db,
    const char* name,
    int argc,
    std::unique_ptr<typename SqlFunction::Context> user_data,
    bool deterministic) {
  int flags = SQLITE_UTF8 | (deterministic ? SQLITE_DETERMINISTIC : 0);
  int ret = sqlite3_create_function_v2(
      db, name, static_cast<int>(argc), flags, user_data.release(),
      sqlite_internal::WrapSqlFunction<SqlFunction>, nullptr, nullptr,
      [](void* ptr) {
        delete static_cast<typename SqlFunction::Context*>(ptr);
      });
  if (ret != SQLITE_OK) {
    return base::ErrStatus("Unable to register function with name %s", name);
  }
  return base::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SQLITE_REGISTER_FUNCTION_H_
