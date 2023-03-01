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
#include "perfetto/base/status.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/protozero/field.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/status.h"
#include "protos/perfetto/trace_processor/blob.pbzero.h"
#include "src/trace_processor/prelude/functions/register_function.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/flamegraph_builder.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace {

using ::perfetto::protos::pbzero::BlobData;

::protozero::ConstBytes AsConstBytes(const SqlValue& value) {
  return {reinterpret_cast<const uint8_t*>(value.AsBytes()), value.bytes_count};
}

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

util::Status InvalidBlobDataArgumentError(const char* function_name,
                                          size_t arg_index,
                                          const char* expected_type) {
  return base::ErrStatus(
      "%s; Argument %zu does not have the expected serialized data: expected "
      "%s",
      function_name, arg_index, expected_type);
}

util::Status SetBlobOutputValue(const char* function_name,
                                protozero::HeapBuffered<BlobData>& data,
                                SqlValue& out,
                                SqlFunction::Destructors& destructors) {
  std::vector<uint8_t> src = data.SerializeAsArray();
  void* dest = malloc(src.size());
  if (dest == nullptr) {
    return base::ErrStatus("%s; Out of memory", function_name);
  }
  memcpy(dest, src.data(), src.size());
  out = SqlValue::Bytes(dest, src.size());
  destructors.bytes_destructor = free;
  return util::OkStatus();
}

// CAT_STACKS(root BLOB/STRING, level_1 BLOB/STRING, …, leaf BLOB/STRING)
// Creates a Stack by concatenating other Stacks. Also accepts strings for which
// it generates a fake Frame
struct CatStacksFunction : public SqlFunction {
  static constexpr char kFunctionName[] = "CAT_STACKS";
  static base::Status Run(void*,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out,
                          Destructors& destructors) {
    protozero::HeapBuffered<BlobData> data;
    auto stack = data->set_stack();

    // Note, this SQL function expects the root frame to be the first argument.
    // BlobData expects the opposite, thus iterates the args in reverse order.
    for (size_t i = argc; i > 0; --i) {
      SqlValue value = sqlite_utils::SqliteValueToSqlValue(argv[i - 1]);
      switch (value.type) {
        case SqlValue::Type::kBytes: {
          BlobData::Decoder decoder(
              reinterpret_cast<const uint8_t*>(value.bytes_value),
              value.bytes_count);
          if (!decoder.has_stack()) {
            return InvalidBlobDataArgumentError(kFunctionName, i, "Stack");
          }
          stack->AppendRawProtoBytes(decoder.stack().data,
                                     decoder.stack().size);
          break;
        }
        case SqlValue::Type::kString: {
          stack->add_entries()->set_name(value.AsString());
          break;
        }
        case SqlValue::Type::kNull:
          break;
        case SqlValue::Type::kLong:
        case SqlValue::Type::kDouble:
          return InvalidStackArgumentError(kFunctionName, i, value);
      }
    }

    return SetBlobOutputValue(kFunctionName, data, out, destructors);
  }
};

// STACK_FROM_STACK_PROFILE_CALLSITE(callsite_id LONG)
// Creates a stack by taking a callsite_id (reference to the
// stack_profile_callsite table) and generating a list of frames (by walking the
// stack_profile_callsite table)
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
    protozero::HeapBuffered<BlobData> data;
    auto stack = data->set_stack();
    stack->add_entries()->set_callsite_id(callsite_id);
    return SetBlobOutputValue(kFunctionName, data, out, destructors);
  }
};

// STACK_FROM_STACK_PROFILE_FRAME(frame_id LONG)
// Creates a stack with just the frame referenced by frame_id (reference to the
// stack_profile_frame table)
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
    protozero::HeapBuffered<BlobData> data;
    auto stack = data->set_stack();
    stack->add_entries()->set_frame_id(frame_id);
    return SetBlobOutputValue(kFunctionName, data, out, destructors);
  }
};

struct FlamegraphFunction : SqlFunction {
  static constexpr char kFunctionName[] = "EXPERIMENTAL_FLAMEGRAPH";
  static constexpr int kArgc = 1;

  static base::Status Run(void*,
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
        ValidateArgument(kFunctionName, 1, SqlValue::Type::kBytes, value.type));

    static constexpr char kFlamegraphHeader[] = "FLAMEGRAPH_V2";
    protozero::HeapBuffered<BlobData> blob_data;
    blob_data->set_header(kFlamegraphHeader);

    base::Status status = ConvertProfileToFlamegraph(
        AsConstBytes(value), *blob_data->set_flamegraph());
    if (!status.ok()) {
      return base::ErrStatus("%s; %s", kFunctionName, status.c_message());
    }

    return SetBlobOutputValue(kFunctionName, blob_data, out, destructors);
  }
};

}  // namespace

base::Status RegisterStackFunctions(sqlite3* db,
                                    TraceProcessorContext* context) {
  RETURN_IF_ERROR(RegisterSqlFunction<CatStacksFunction>(
      db, CatStacksFunction::kFunctionName, -1, nullptr));
  RETURN_IF_ERROR(RegisterSqlFunction<StackFromStackProfileFrameFunction>(
      db, StackFromStackProfileFrameFunction::kFunctionName, 1,
      context->storage.get()));
  RETURN_IF_ERROR(RegisterSqlFunction<StackFromStackProfileCallsiteFunction>(
      db, StackFromStackProfileCallsiteFunction::kFunctionName, 1,
      context->storage.get()));
  RETURN_IF_ERROR(RegisterSqlFunction<FlamegraphFunction>(
      db, FlamegraphFunction::kFunctionName, 1, nullptr));

  return util::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
