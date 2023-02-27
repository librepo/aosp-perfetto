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
<<<<<<< HEAD
#include <type_traits>
=======
>>>>>>> e46a72afa (dev)
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
<<<<<<< HEAD
=======
#include "perfetto/ext/base/string_view.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/protozero/field.h"
#include "perfetto/protozero/packed_repeated_fields.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/proto_utils.h"
>>>>>>> e46a72afa (dev)
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/status.h"
#include "protos/perfetto/trace_processor/blob.pbzero.h"
<<<<<<< HEAD
=======
#include "protos/perfetto/trace_processor/flamegraph.pbzero.h"
#include "protos/perfetto/trace_processor/profile_builder.pbzero.h"
>>>>>>> e46a72afa (dev)
#include "src/trace_processor/prelude/functions/register_function.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace {

using protos::pbzero::BlobData;
<<<<<<< HEAD
=======
using protos::pbzero::FlamegraphData;
using protos::pbzero::StackData;
>>>>>>> e46a72afa (dev)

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

<<<<<<< HEAD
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
=======
template <typename FieldMetadata>
util::Status ExtractBlobArgument(const char* function_name,
                                 size_t arg_index,
                                 const SqlValue& value,
                                 protozero::ConstBytes& out) {
  RETURN_IF_ERROR(ValidateArgument(function_name, arg_index,
                                   SqlValue::Type::kBytes, value.type));
  protozero::ProtoDecoder decoder(value.bytes_value, value.bytes_count);
  protozero::Field field = decoder.ReadField();

  if (!field.valid() && field.id() == FieldMetadata::kFieldId) {
    return base::ErrStatus(
        "%s; Blob argument %zu does could not be parsed as a proto: expected "
        "id %" PRIu16 " actual %" PRIu16,
        function_name, arg_index, FieldMetadata::kFieldId, field.id());
  }

  if (field.id() != FieldMetadata::kFieldId ||
      field.type() != protozero::proto_utils::ProtoWireType::kLengthDelimited) {
    return base::ErrStatus(
        "%s; Blob argument %zu does not have expected type: expected id "
        "%" PRIu16 ", actual %" PRIu16,
        function_name, arg_index, FieldMetadata::kFieldId, field.id());
  }

  if (decoder.bytes_left() != 0) {
    return base::ErrStatus("%s; Blob argument %zu has more than one message",
                           function_name, arg_index);
  }

  out = field.as_bytes();
  return util::OkStatus();
}

util::Status SetBlobOutputValue(const char* function_name,
                                protozero::HeapBuffered<BlobData>& blob_data,
                                SqlValue& out,
                                SqlFunction::Destructors& destructors) {
  std::vector<uint8_t> src = blob_data.SerializeAsArray();
>>>>>>> e46a72afa (dev)
  void* dest = malloc(src.size());
  if (dest == nullptr) {
    return base::ErrStatus("%s; Out of memory", function_name);
  }
  memcpy(dest, src.data(), src.size());
  out = SqlValue::Bytes(dest, src.size());
  destructors.bytes_destructor = free;
  return util::OkStatus();
}

<<<<<<< HEAD
// CAT_STACKS(root BLOB/STRING, level_1 BLOB/STRING, …, leaf BLOB/STRING)
// Creates a Stack by concatenating other Stacks. Also accepts strings for which
// it generates a fake Frame
=======
util::Status AddStackFromArgument(const char* function_name,
                                  size_t arg_index,
                                  sqlite3_value* arg,
                                  StackData& stack_data) {
  SqlValue value = sqlite_utils::SqliteValueToSqlValue(arg);
  switch (value.type) {
    case SqlValue::Type::kBytes: {
      protozero::ConstBytes raw_stack;
      RETURN_IF_ERROR(ExtractBlobArgument<BlobData::FieldMetadata_Stack>(
          function_name, arg_index, value, raw_stack));
      stack_data.AppendRawProtoBytes(raw_stack.data, raw_stack.size);
      break;
    }
    case SqlValue::Type::kString: {
      stack_data.add_frames()->set_name(value.AsString());
      break;
    }
    case SqlValue::Type::kNull:
      break;
    case SqlValue::Type::kLong:
    case SqlValue::Type::kDouble:
      return base::ErrStatus(
          "%s; Argument %zu does not have expected type: expected "
          "%s or %s, actual %s",
          function_name, arg_index,
          sqlite_utils::SqliteTypeToFriendlyString(SqlValue::Type::kBytes),
          sqlite_utils::SqliteTypeToFriendlyString(SqlValue::Type::kString),
          sqlite_utils::SqliteTypeToFriendlyString(value.type));
  }
  return util::OkStatus();
}

>>>>>>> e46a72afa (dev)
struct CatStacksFunction : public SqlFunction {
  static constexpr char kFunctionName[] = "CAT_STACKS";
  using Context = TraceStorage;
  static base::Status Run(TraceStorage*,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out,
                          Destructors& destructors) {
<<<<<<< HEAD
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
=======
    protozero::HeapBuffered<BlobData> blob_data;
    StackData* stack_data = blob_data->set_stack();

    for (size_t i = 0; i < argc; ++i) {
      RETURN_IF_ERROR(
          AddStackFromArgument(kFunctionName, i + 1, argv[i], *stack_data));
    }

    return SetBlobOutputValue(kFunctionName, blob_data, out, destructors);
  }
};

>>>>>>> e46a72afa (dev)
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

<<<<<<< HEAD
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
=======
    protozero::HeapBuffered<BlobData> blob_data;
    blob_data->set_stack()->add_frames()->set_callsite_id(
        static_cast<uint32_t>(value.AsLong()));

    return SetBlobOutputValue(kFunctionName, blob_data, out, destructors);
  }
};

>>>>>>> e46a72afa (dev)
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

<<<<<<< HEAD
    uint32_t frame_id = static_cast<uint32_t>(value.AsLong());
    protozero::HeapBuffered<BlobData> data;
    auto stack = data->set_stack();
    stack->add_entries()->set_frame_id(frame_id);
    return SetBlobOutputValue(kFunctionName, data, out, destructors);
  }
};

=======
    protozero::HeapBuffered<BlobData> blob_data;
    blob_data->set_stack()->add_frames()->set_frame_id(
        static_cast<uint32_t>(value.AsLong()));

    return SetBlobOutputValue(kFunctionName, blob_data, out, destructors);
  }
};

template <typename Function>
typename Function::AggregateState* GetOrCreateAggregateState(
    sqlite3_context* ctx) {
  using AggregateState = typename Function::AggregateState;
  AggregateState** agg_state_ptr = reinterpret_cast<AggregateState**>(
      sqlite3_aggregate_context(ctx, sizeof(AggregateState*)));
  if (!agg_state_ptr) {
    sqlite3_result_error(ctx, "Failed to allocate aggregate context", -1);
    return nullptr;
  }

  if (!*agg_state_ptr) {
    std::unique_ptr<AggregateState> state;
    using Context = typename Function::Context;
    Context* ud = static_cast<Context*>(sqlite3_user_data(ctx));
    util::Status status = Function::CreateState(ud, state);
    if (!status.ok()) {
      sqlite3_result_error(ctx, status.c_message(), -1);
      return nullptr;
    }
    *agg_state_ptr = state.release();
  }
  return *agg_state_ptr;
}

template <typename Function>
std::unique_ptr<typename Function::AggregateState> ReleaseAggregateState(
    sqlite3_context* ctx) {
  using AggregateState = typename Function::AggregateState;
  AggregateState** agg_state_ptr =
      reinterpret_cast<AggregateState**>(sqlite3_aggregate_context(ctx, 0));

  if (!agg_state_ptr) {
    return nullptr;
  }

  std::unique_ptr<AggregateState> state(*agg_state_ptr);
  *agg_state_ptr = nullptr;
  return std::move(state);
}

template <typename Function>
static void WrapStep(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
  auto* state = GetOrCreateAggregateState<Function>(ctx);
  if (!state) {
    return;
  }
  state->Step(argc, argv);
}

template <typename Function>
static void WrapFinal(sqlite3_context* ctx) {
  auto state = ReleaseAggregateState<Function>(ctx);
  if (!state) {
    return;
  }

  SqlValue value{};
  SqlFunction::Destructors destructors{};
  base::Status status = state->Value(value, destructors);
  if (!status.ok()) {
    sqlite3_result_error(ctx, status.c_message(), -1);
    return;
  }
  sqlite_utils::ReportSqlValue(ctx, value, destructors.string_destructor,
                               destructors.bytes_destructor);
}

template <typename Function>
void WrapValue(sqlite3_context* ctx) {
  auto state = GetOrCreateAggregateState<Function>(ctx);
  if (!state) {
    return;
  }

  SqlValue value{};
  SqlFunction::Destructors destructors{};
  base::Status status = state->Value(value, destructors);
  if (!status.ok()) {
    sqlite3_result_error(ctx, status.c_message(), -1);
    return;
  }
  sqlite_utils::ReportSqlValue(ctx, value, destructors.string_destructor,
                               destructors.bytes_destructor);
}

template <typename Function>
void WrapInverse(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
  auto* state = GetOrCreateAggregateState<Function>(ctx);
  if (!state) {
    return;
  }
  state->Inverse(argc, argv);
}

template <typename Function>
base::Status RegisterSqlAggregateFunction(sqlite3* db,
                                          typename Function::Context* ctx,
                                          bool deterministic = true) {
  int flags = SQLITE_UTF8 | (deterministic ? SQLITE_DETERMINISTIC : 0);
  int ret = sqlite3_create_function_v2(
      db, Function::kFunctionName, Function::kArgc, flags, ctx, nullptr,
      WrapStep<Function>, WrapFinal<Function>, nullptr);
  if (ret != SQLITE_OK) {
    return base::ErrStatus("Unable to register function with name %s",
                           Function::kFunctionName);
  }
  return base::OkStatus();
}

template <typename Function>
static base::Status RegisterSqlWindowFunction(sqlite3* db,
                                              typename Function::Context* ctx,
                                              bool deterministic = true) {
  int flags = SQLITE_UTF8 | (deterministic ? SQLITE_DETERMINISTIC : 0);
  int ret = sqlite3_create_window_function(
      db, Function::kFunctionName, Function::kArgc, flags, ctx,
      WrapStep<Function>, WrapFinal<Function>, WrapValue<Function>,
      WrapInverse<Function>, nullptr);
  if (ret != SQLITE_OK) {
    return base::ErrStatus("Unable to register function with name %s",
                           Function::kFunctionName);
  }
  return base::OkStatus();
}

struct FlamegraphFunction : SqlFunction {
 public:
  static constexpr char kFunctionName[] = "FLAMEGRAPH";
  static constexpr int kArgc = 2;
  using Context = TraceStorage;
  using AggregateState = FlamegraphFunction;

  static util::Status CreateState(TraceStorage*,
                                  std::unique_ptr<FlamegraphFunction>& state) {
    state.reset(new FlamegraphFunction());
    return util::OkStatus();
  }

  util::Status Step(int argc, sqlite3_value** argv) {
    PERFETTO_CHECK(argc == kArgc);
    SqlValue blob_data = sqlite_utils::SqliteValueToSqlValue(argv[0]);
    SqlValue value = sqlite_utils::SqliteValueToSqlValue(argv[1]);
    if (blob_data.is_null()) {
      return util::OkStatus();
    }

    protozero::ConstBytes raw_stack;
    RETURN_IF_ERROR(ExtractBlobArgument<BlobData::FieldMetadata_Stack>(
        kFunctionName, 1, blob_data, raw_stack));

    RETURN_IF_ERROR(
        ValidateArgument(kFunctionName, 2, SqlValue::Type::kLong, value.type));

    Node* node = &root_;
    StackData::Decoder stack_dec(raw_stack);
    for (auto it = stack_dec.frames(); it; ++it) {
      protos::pbzero::Frame_Decoder frame(it->as_bytes());
      if (frame.has_name()) {
        node = &node->children[frame.name().ToStdString()];
      }  // TODO: Others
    }
    // TODO: Support multiple sizes
    node->values.resize(1);
    node->values[0] += static_cast<uint64_t>(value.AsLong());

    return util::OkStatus();
  }

  util::Status Value(SqlValue& out, Destructors& destructors) {
    static constexpr char kFlamegraphHeader[] = "FLAMEGRAPH_V2";
    protozero::HeapBuffered<protos::pbzero::BlobData> blob_data;
    blob_data->set_header(kFlamegraphHeader);
    AddChildren(root_, *blob_data->set_flamegraph()->set_root());
    return SetBlobOutputValue(kFunctionName, blob_data, out, destructors);
  }

 private:
  struct Node {
    std::vector<uint64_t> values;
    std::unordered_map<std::string, Node> children;
  };

  void AddChildren(const Node& node,
                   protos::pbzero::FlamegraphData_Node& pb_node) {
    for (const auto& entry : node.children) {
      auto* n = pb_node.add_children();
      n->set_name(entry.first);
      protozero::PackedVarInt values;
      for (uint64_t value : entry.second.values) {
        values.Append(value);
      }
      n->set_self_values(values);
      AddChildren(entry.second, *n);
    }
  }

  Node root_;
};

struct AggStacksFunction : public SqlFunction {
  static constexpr char kFunctionName[] = "AGG_STACKS";
  static constexpr int kArgc = 1;
  using Context = TraceStorage;
  using AggregateState = AggStacksFunction;

  static util::Status CreateState(TraceStorage*,
                                  std::unique_ptr<AggStacksFunction>& state) {
    state.reset(new AggStacksFunction());
    return util::OkStatus();
  }

  util::Status Step(int argc, sqlite3_value** argv) {
    PERFETTO_CHECK(argc == 1u);

    protozero::HeapBuffered<StackData> stack;
    RETURN_IF_ERROR(
        AddStackFromArgument(kFunctionName, 1, argv[0], *stack.get()));

    std::vector<uint8_t> src = stack.SerializeAsArray();
    buffer_.insert(buffer_.end(), src.begin(), src.end());
    return util::OkStatus();
  }

  util::Status Inverse(int argc, sqlite3_value** argv) {
    PERFETTO_CHECK(argc == 1u);
    SqlValue stack = sqlite_utils::SqliteValueToSqlValue(argv[0]);
    buffer_.erase(buffer_.begin(),
                  buffer_.begin() + static_cast<ssize_t>(stack.bytes_count));
    return util::OkStatus();
  }

  util::Status Value(SqlValue& out, Destructors& destructors) {
    uint8_t* buf = reinterpret_cast<uint8_t*>(malloc(
        buffer_.size() + protozero::proto_utils::kMaxSimpleFieldEncodedSize));
    if (buf == nullptr) {
      return base::ErrStatus("%s; Out of memory", kFunctionName);
    }

    uint8_t* pos = buf;
    pos = protozero::proto_utils::WriteVarInt(
        protozero::proto_utils::MakeTagLengthDelimited(
            BlobData::FieldMetadata_Stack::kFieldId),
        pos);
    pos = protozero::proto_utils::WriteVarInt(buffer_.size(), pos);

    pos = std::copy(buffer_.begin(), buffer_.end(), pos);
    out = SqlValue::Bytes(buf, static_cast<size_t>(pos - buf));
    destructors.bytes_destructor = free;

    return util::OkStatus();
  }

 private:
  std::deque<uint8_t> buffer_;
};

>>>>>>> e46a72afa (dev)
}  // namespace

base::Status RegisterStackFunctions(sqlite3* db,
                                    TraceProcessorContext* context) {
  RETURN_IF_ERROR(RegisterSqlFunction<CatStacksFunction>(
      db, CatStacksFunction::kFunctionName, -1, context->storage.get()));
<<<<<<< HEAD
=======
  RETURN_IF_ERROR(
      RegisterSqlWindowFunction<AggStacksFunction>(db, context->storage.get()));
>>>>>>> e46a72afa (dev)
  RETURN_IF_ERROR(RegisterSqlFunction<StackFromStackProfileFrameFunction>(
      db, StackFromStackProfileFrameFunction::kFunctionName, 1,
      context->storage.get()));
  RETURN_IF_ERROR(RegisterSqlFunction<StackFromStackProfileCallsiteFunction>(
      db, StackFromStackProfileCallsiteFunction::kFunctionName, 1,
      context->storage.get()));

<<<<<<< HEAD
=======
  RETURN_IF_ERROR(RegisterSqlAggregateFunction<FlamegraphFunction>(
      db, context->storage.get()));

>>>>>>> e46a72afa (dev)
  return util::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
