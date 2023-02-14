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

#include "src/trace_processor/prelude/functions/stack_functions.h"
#include <cstdint>
#include <cstring>
#include <deque>
#include <iterator>
#include <type_traits>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/status.h"
#include "protos/perfetto/trace_processor/blob.pbzero.h"
#include "src/trace_processor/prelude/functions/register_function.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace {

using protos::pbzero::FrameBlob;
using protos::pbzero::StackBlob;

util::Status ValidateArgument(const char* function_name,
                              size_t arg_index,
                              const SqlValue::Type& expected_type,
                              const SqlValue::Type& actual_type) {
  if (actual_type == expected_type) {
    return util::OkStatus();
  }
  return base::ErrStatus(
      "%s; Argument %zu does not have expected type: "
      "expected "
      "%s, actual %s",
      function_name, arg_index,
      sqlite_utils::SqliteTypeToFriendlyString(expected_type),
      sqlite_utils::SqliteTypeToFriendlyString(actual_type));
}

util::Status InvalidStackArgumentError(const char* function_name,
                                       size_t arg_index,
                                       const SqlValue& value) {
  return base::ErrStatus(
      "%s; Argument %zu does not have expected type: expected "
      "%s or %s, actual %s",
      function_name, arg_index,
      sqlite_utils::SqliteTypeToFriendlyString(SqlValue::Type::kBytes),
      sqlite_utils::SqliteTypeToFriendlyString(SqlValue::Type::kString),
      sqlite_utils::SqliteTypeToFriendlyString(value.type));
}

util::Status SetBlobOutputValue(const char* function_name,
                                const std::vector<uint8_t>& src,
                                SqlValue& out,
                                SqlFunction::Destructors& destructors) {
  void* dest = malloc(src.size());
  if (dest == nullptr) {
    return base::ErrStatus("%s; Out of memory", function_name);
  }
  memcpy(dest, src.data(), src.size());
  out = SqlValue::Bytes(dest, src.size());
  destructors.bytes_destructor = free;
  return util::OkStatus();
}

struct CatStacksFunction : public SqlFunction {
  static constexpr char kFunctionName[] = "CAT_STACKS";
  using Context = TraceStorage;
  static base::Status Run(TraceStorage*,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out,
                          Destructors& destructors) {
    protozero::HeapBuffered<StackBlob> stack;

    for (size_t i = 0; i < argc; ++i) {
      SqlValue value = sqlite_utils::SqliteValueToSqlValue(argv[i]);
      switch (value.type) {
        case SqlValue::Type::kBytes:
          stack->AppendRawProtoBytes(value.bytes_value, value.bytes_count);
          break;
        case SqlValue::Type::kString: {
          stack->add_frame()->set_name(value.AsString());
          break;
        }
        case SqlValue::Type::kNull:
          break;
        case SqlValue::Type::kLong:
        case SqlValue::Type::kDouble:
          return InvalidStackArgumentError(kFunctionName, i + 1, value);
      }
    }

    return SetBlobOutputValue(kFunctionName, stack.SerializeAsArray(), out,
                              destructors);
  }
};

struct StackFromStackProfileCallsiteFunction : public SqlFunction {
  static constexpr char kFunctionName[] = "STACK_FROM_STACK_PROFILE_CALLSITE";
  static constexpr int kArgc = 1;
  using Context = TraceStorage;
  static base::Status Run(TraceStorage* storage,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out,
                          Destructors& destructors) {
    PERFETTO_CHECK(argc == kArgc);
    SqlValue value = sqlite_utils::SqliteValueToSqlValue(argv[0]);
    if (value.is_null()) {
      return util::OkStatus();
    }

    RETURN_IF_ERROR(
        ValidateArgument(kFunctionName, 1, SqlValue::Type::kLong, value.type));

    if (value.AsLong() > std::numeric_limits<uint32_t>::max() ||
        !storage->stack_profile_callsite_table()
             .FindById(tables::StackProfileCallsiteTable::Id(
                 static_cast<uint32_t>(value.AsLong())))
             .has_value()) {
      return base::ErrStatus("%s; callsite_id does not exist: %" PRId64,
                             kFunctionName, value.AsLong());
    }

    uint32_t callsite_id = static_cast<uint32_t>(value.AsLong());
    protozero::HeapBuffered<StackBlob> stack;
    stack->add_frame()->set_callsite_id(callsite_id);
    return SetBlobOutputValue(kFunctionName, stack.SerializeAsArray(), out,
                              destructors);
  }
};

struct StackFromStackProfileFrameFunction : public SqlFunction {
  static constexpr char kFunctionName[] = "STACK_FROM_STACK_PROFILE_FRAME";
  static constexpr int kArgc = 1;
  using Context = TraceStorage;
  static base::Status Run(TraceStorage* storage,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out,
                          Destructors& destructors) {
    PERFETTO_CHECK(argc == kArgc);
    SqlValue value = sqlite_utils::SqliteValueToSqlValue(argv[0]);
    if (value.is_null()) {
      return util::OkStatus();
    }

    RETURN_IF_ERROR(
        ValidateArgument(kFunctionName, 1, SqlValue::Type::kLong, value.type));

    if (value.AsLong() > std::numeric_limits<uint32_t>::max() ||
        !storage->stack_profile_frame_table()
             .FindById(tables::StackProfileFrameTable::Id(
                 static_cast<uint32_t>(value.AsLong())))
             .has_value()) {
      return base::ErrStatus("%s; frame_id does not exist: %" PRId64,
                             kFunctionName, value.AsLong());
    }

    uint32_t frame_id = static_cast<uint32_t>(value.AsLong());
    protozero::HeapBuffered<StackBlob> stack;
    stack->add_frame()->set_frame_id(frame_id);
    return SetBlobOutputValue(kFunctionName, stack.SerializeAsArray(), out,
                              destructors);
  }
};

}  // namespace

base::Status RegisterStackFunctions(sqlite3* db,
                                    TraceProcessorContext* context) {
  RETURN_IF_ERROR(RegisterSqlFunction<CatStacksFunction>(
      db, CatStacksFunction::kFunctionName, -1, context->storage.get()));
  RETURN_IF_ERROR(RegisterSqlFunction<StackFromStackProfileFrameFunction>(
      db, StackFromStackProfileFrameFunction::kFunctionName, 1,
      context->storage.get()));
  RETURN_IF_ERROR(RegisterSqlFunction<StackFromStackProfileCallsiteFunction>(
      db, StackFromStackProfileCallsiteFunction::kFunctionName, 1,
      context->storage.get()));

  return util::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
