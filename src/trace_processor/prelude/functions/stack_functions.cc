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
#include "perfetto/ext/base/string_view.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/protozero/field.h"
#include "perfetto/protozero/packed_repeated_fields.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/proto_utils.h"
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

using protos::pbzero::FrameData;

template <typename FieldMetadata>
util::Status OutputUint32AsBlob(const char* function_name,
                                uint32_t value,
                                SqlValue& out,
                                SqlFunction::Destructors& destructors) {
  static_assert(
      std::is_same<typename FieldMetadata::cpp_field_type, uint32_t>::value);
  static_assert(FieldMetadata::kProtoFieldType ==
                protozero::proto_utils::ProtoSchemaType::kUint32);
  protozero::proto_utils::StaticAssertSingleBytePreamble<
      FieldMetadata::kFieldId>();
  // 1 (preamble) + 5 (max serialized size of uint32)
  uint8_t* dest = reinterpret_cast<uint8_t*>(malloc(6));
  if (dest == nullptr) {
    return base::ErrStatus("%s; Out of memory", function_name);
  }
  uint8_t* pos = reinterpret_cast<uint8_t*>(dest);
  pos = protozero::proto_utils::WriteVarInt(
      protozero::proto_utils::MakeTagVarInt(FieldMetadata::kFieldId), pos);
  pos = protozero::proto_utils::WriteVarInt(value, pos);
  out = SqlValue::Bytes(dest, static_cast<size_t>(pos - dest));
  destructors.bytes_destructor = free;
  return util::OkStatus();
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

template <typename Container>
util::Status AddFramesFromArgument(const char* function_name,
                                   size_t arg_index,
                                   sqlite3_value* arg,
                                   Container& container) {
  SqlValue stack = sqlite_utils::SqliteValueToSqlValue(arg);
  switch (stack.type) {
    case SqlValue::Type::kBytes:
      container.insert(container.end(),
                       reinterpret_cast<const uint8_t*>(stack.bytes_value),
                       reinterpret_cast<const uint8_t*>(stack.bytes_value) +
                           stack.bytes_count);
      break;
    case SqlValue::Type::kString: {
      constexpr int kFieldId = FrameData::FieldMetadata_Name::kFieldId;
      const uint8_t* name = reinterpret_cast<const uint8_t*>(stack.AsString());
      size_t len = strlen(stack.AsString());
      PERFETTO_DCHECK(len < protozero::proto_utils::kMaxMessageLength);
      protozero::proto_utils::StaticAssertSingleBytePreamble<kFieldId>();
      uint8_t buffer[1 + protozero::proto_utils::kMessageLengthFieldSize];
      uint8_t* pos = buffer;
      pos = protozero::proto_utils::WriteVarInt(
          protozero::proto_utils::MakeTagLengthDelimited(kFieldId), pos);
      pos =
          protozero::proto_utils::WriteVarInt(static_cast<uint32_t>(len), pos);
      container.insert(container.end(), buffer, pos);
      container.insert(container.end(), name, name + len);
      break;
    }

    case SqlValue::Type::kNull:
      return util::OkStatus();
    case SqlValue::Type::kLong:
    case SqlValue::Type::kDouble:
      return InvalidStackArgumentError(function_name, arg_index, stack);
  }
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
    std::vector<uint8_t> stack_data;

    for (size_t i = 0; i < argc; ++i) {
      RETURN_IF_ERROR(
          AddFramesFromArgument(kFunctionName, i + 1, argv[i], stack_data));
    }

    return SetBlobOutputValue(kFunctionName, stack_data, out, destructors);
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
    return OutputUint32AsBlob<FrameData::FieldMetadata_CallsiteId>(
        kFunctionName, callsite_id, out, destructors);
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
    return OutputUint32AsBlob<FrameData::FieldMetadata_FrameId>(
        kFunctionName, frame_id, out, destructors);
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
