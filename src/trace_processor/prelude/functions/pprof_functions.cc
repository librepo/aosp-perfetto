/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include "src/trace_processor/prelude/functions/pprof_functions.h"
#include <malloc.h>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/protozero/packed_repeated_fields.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/status.h"
#include "protos/perfetto/trace_processor/flamegraph.pbzero.h"
#include "protos/perfetto/trace_processor/profile_builder.pbzero.h"
#include "protos/third_party/pprof/profile.gen.h"
#include "src/trace_processor/db/typed_column.h"
#include "src/trace_processor/prelude/functions/register_function.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables.h"
#include "src/trace_processor/tables/slice_tables.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/profile_builder.h"
#include "src/trace_processor/util/status_macros.h"

#include <cinttypes>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// TODO(carlscab): We currently recreate the GProfileBuilder for every group. We
// should cache this somewhere maybe even have a helper table that stores all
// this data.

namespace perfetto {
namespace trace_processor {
namespace {

using perfetto::third_party::perftools::profiles::gen::Profile;

template <typename T, typename... Args>
std::unique_ptr<T> MakeUnique(Args&&... args) {
  return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

void SetSqliteError(sqlite3_context* ctx, const base::Status& status) {
  PERFETTO_CHECK(!status.ok());
  sqlite3_result_error(ctx, status.c_message(), -1);
}

void SetSqliteError(sqlite3_context* ctx,
                    const std::string& function_name,
                    const base::Status& status) {
  SetSqliteError(ctx, base::ErrStatus("%s: %s", function_name.c_str(),
                                      status.c_message()));
}

class ProfileFunctionBase {
 public:
  static base::Status Register(sqlite3* db,
                               std::unique_ptr<ProfileFunctionBase> function) {
    int flags = SQLITE_UTF8 | SQLITE_DETERMINISTIC;
    // Keep a copy of the name. If registration fails function will be deleted
    // and thus the name will no longer be available for the error message.
    std::string function_name = function->name();
    int n_arg = function->GetArgumentCount();
    int ret = sqlite3_create_function_v2(db, function_name.c_str(), n_arg,
                                         flags, function.release(), nullptr,
                                         Step, Final, Destroy);
    if (ret != SQLITE_OK) {
      return base::ErrStatus("Unable to register function with name %s",
                             function_name.c_str());
    }
    return base::OkStatus();
  }

  virtual ~ProfileFunctionBase() {}

 protected:
  ProfileFunctionBase(const TraceProcessorContext* tp_context,
                      std::string name,
                      bool annotate_callsites)
      : tp_context_(tp_context),
        name_(std::move(name)),
        annotate_callsites_(annotate_callsites) {}

  protozero::PackedVarInt sample_value_;

 private:
  static std::unique_ptr<GProfileBuilder> ReleaseProfileBuilder(
      sqlite3_context* ctx) {
    GProfileBuilder** builder =
        reinterpret_cast<GProfileBuilder**>(sqlite3_aggregate_context(ctx, 0));

    if (!builder) {
      return nullptr;
    }

    return std::unique_ptr<GProfileBuilder>(*builder);
  }

  static void Step(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
    ProfileFunctionBase* func =
        reinterpret_cast<ProfileFunctionBase*>(sqlite3_user_data(ctx));

    base::Status status = func->StepImpl(ctx, argc, argv);

    if (!status.ok()) {
      SetSqliteError(ctx, func->name(), status);
    }
  }

  static void Final(sqlite3_context* ctx) {
    std::unique_ptr<GProfileBuilder> builder = ReleaseProfileBuilder(ctx);
    if (!builder) {
      return;
    }

    // TODO(carlscab): A lot of copies are happening here.
    std::string profile_proto = builder->Build();

    std::unique_ptr<uint8_t[], base::FreeDeleter> data(
        static_cast<uint8_t*>(malloc(profile_proto.size())));
    memcpy(data.get(), profile_proto.data(), profile_proto.size());
    sqlite3_result_blob(ctx, data.release(),
                        static_cast<int>(profile_proto.size()), free);
  }

  static void Destroy(void* p_app) {
    delete reinterpret_cast<ProfileFunctionBase*>(p_app);
  }

  static base::Status GetCallsiteId(sqlite3_value* arg, uint32_t& callsite_id) {
    int64_t value = sqlite3_value_int64(arg);

    if (value < 0 || value > std::numeric_limits<uint32_t>::max()) {
      return base::ErrStatus("invalid callsite_id value %" PRId64, value);
    }

    callsite_id = static_cast<uint32_t>(value);
    return util::OkStatus();
  }

  virtual base::Status ValidateArguments(int argc,
                                         sqlite3_value** argv) const = 0;
  // Will only be called if ValidateArguments returned successfully.
  virtual base::Status GetSampleTypes(
      int argc,
      sqlite3_value** argv,
      std::vector<GProfileBuilder::ValueType>& sample_types) const = 0;

  // Will only be called if ValidateArguments returned successfully.
  virtual base::Status UpdateSampleValue(int argc, sqlite3_value** argv) = 0;

  // Returns number of arguments expected by the function. -1 for variable
  // number of arguments.
  virtual int GetArgumentCount() const = 0;

  const std::string& name() const { return name_; }

  base::Status StepImpl(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
    GProfileBuilder** builder = reinterpret_cast<GProfileBuilder**>(
        sqlite3_aggregate_context(ctx, sizeof(GProfileBuilder*)));
    if (!builder) {
      return base::ErrStatus("Failed to allocate aggregate context");
    }

    if (!*builder) {
      RETURN_IF_ERROR(ValidateArguments(argc, argv));
      RETURN_IF_ERROR(ValidateCallsiteIdArgument(argc, argv));
      RETURN_IF_ERROR(CreateProfileBuilder(argc, argv, builder));
    }

    SqlValue value = sqlite_utils::SqliteValueToSqlValue(argv[0]);
    if (value.type == SqlValue::kLong) {
      // Needs to be initialized to avoid compiler warning. Do it to a most
      // likely invalid callsite_id.
      uint32_t callsite_id = std::numeric_limits<uint32_t>::max();
      RETURN_IF_ERROR(GetCallsiteId(argv[0], callsite_id));
      RETURN_IF_ERROR(UpdateSampleValue(argc, argv));
      if (!(*builder)->AddSample(callsite_id, sample_value_)) {
        return base::ErrStatus("invalid callsite_id: %" PRIu32, callsite_id);
      }
      return util::OkStatus();
    }
    if (value.type == SqlValue::kBytes) {
      protos::pbzero::Stack_Decoder decoder(
          reinterpret_cast<const uint8_t*>(value.bytes_value),
          value.bytes_count);
      RETURN_IF_ERROR(UpdateSampleValue(argc, argv));
      if (!(*builder)->AddSample(decoder, sample_value_)) {
        return base::ErrStatus("Failed to add callstack");
      }
      return util::OkStatus();
    }
    return base::ErrStatus("Expected callsite_id or callstack");
  }

  base::Status CreateProfileBuilder(int argc,
                                    sqlite3_value** argv,
                                    GProfileBuilder** builder) {
    std::vector<GProfileBuilder::ValueType> sample_types;
    RETURN_IF_ERROR(GetSampleTypes(argc, argv, sample_types));
    *builder = new GProfileBuilder(tp_context_, std::move(sample_types),
                                   annotate_callsites_);
    return util::OkStatus();
  }

  base::Status ValidateCallsiteIdArgument(int argc, sqlite3_value**) const {
    if (argc < 1) {
      return base::ErrStatus("missing argument callstack_id");
    }

    // base::Status status =
    //     sqlite_utils::TypeCheckSqliteValue(argv[0], SqlValue::kLong);
    // if (!status.ok()) {
    //   return base::ErrStatus("argument 1; value %s", status.c_message());
    // }

    return util::OkStatus();
  }

  const TraceProcessorContext* const tp_context_;
  const std::string name_;
  const bool annotate_callsites_;
};

class PerfProfileFunction : public ProfileFunctionBase {
 public:
  PerfProfileFunction(const TraceProcessorContext* context,
                      std::string name,
                      bool annotate_callsites)
      : ProfileFunctionBase(context, name, annotate_callsites) {
    sample_value_.Append(1);
  }

 private:
  int GetArgumentCount() const override { return 1; }

  base::Status ValidateArguments(int argc, sqlite3_value**) const override {
    if (GetArgumentCount() != argc) {
      return base::ErrStatus(
          "invalid number of args; "
          "expected %d, received %d",
          GetArgumentCount(), argc);
    }
    return util::OkStatus();
  }

  base::Status GetSampleTypes(
      int,
      sqlite3_value**,
      std::vector<GProfileBuilder::ValueType>& sample_types) const override {
    sample_types = {{"samples", "count"}};
    return util::OkStatus();
  }

  base::Status UpdateSampleValue(int, sqlite3_value**) override {
    return util::OkStatus();
  }
};

class ProfileFunction : public ProfileFunctionBase {
 public:
  ProfileFunction(const TraceProcessorContext* context,
                  std::string name,
                  bool annotate_callsites)
      : ProfileFunctionBase(context, name, annotate_callsites) {}

 private:
  int GetArgumentCount() const override { return -1; }

  base::Status GetSampleTypes(
      int argc,
      sqlite3_value** argv,
      std::vector<GProfileBuilder::ValueType>& sample_types) const override {
    std::vector<GProfileBuilder::ValueType> tmp;

    PERFETTO_CHECK(argc > 1 && (argc - 1) % 3 == 0);

    for (int i = 1; i < argc; i += 3) {
      GProfileBuilder::ValueType value_type;
      value_type.type =
          reinterpret_cast<const char*>(sqlite3_value_text(argv[i]));
      value_type.unit =
          reinterpret_cast<const char*>(sqlite3_value_text(argv[i + 1]));
      tmp.push_back(std::move(value_type));
    }

    sample_types = std::move(tmp);
    return util::OkStatus();
  }

  base::Status ValidateArguments(int argc,
                                 sqlite3_value** argv) const override {
    if (argc == 0) {
      return base::ErrStatus(
          "arguments missing; expected callsite_id, type, unit, and value");
    }
    if (argc == 1) {
      return base::ErrStatus(
          "arguments missing; expected type, unit, and value");
    }

    for (int i = 1; i < argc;) {
      base::Status status =
          sqlite_utils::TypeCheckSqliteValue(argv[i], SqlValue::kString);
      if (!status.ok()) {
        return base::ErrStatus("argument %d; type %s", i + 1,
                               status.c_message());
      }
      ++i;
      if (i == argc) {
        return base::ErrStatus("arguments missing; expected unit, value");
      }
      status = sqlite_utils::TypeCheckSqliteValue(argv[i], SqlValue::kString);
      if (!status.ok()) {
        return base::ErrStatus("argument %d; unit %s", i + 1,
                               status.c_message());
      }
      ++i;
      if (i == argc) {
        return base::ErrStatus("argument missing; expected value");
      }
      status = sqlite_utils::TypeCheckSqliteValue(argv[i], SqlValue::kLong);
      if (!status.ok()) {
        return base::ErrStatus("argument %d; value %s", i + 1,
                               status.c_message());
      }
      ++i;
    }
    return util::OkStatus();
  }

  base::Status UpdateSampleValue(int argc, sqlite3_value** argv) override {
    PERFETTO_CHECK(argc >= 4 && (argc - 1) % 3 == 0);

    sample_value_.Reset();

    for (int i = 3; i < argc; i += 3) {
      sample_value_.Append(sqlite3_value_int64(argv[i]));
    }

    return util::OkStatus();
  }
};

struct CatFramesFunction : public SqlFunction {
  using Context = TraceStorage;
  static base::Status Run(TraceStorage*,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out,
                          Destructors& destructors) {
    size_t size = 0;
    for (size_t i = 0; i < argc; ++i) {
      if (sqlite3_value_type(argv[i]) != SQLITE_BLOB &&
          sqlite3_value_type(argv[i]) != SQLITE_NULL) {
        return base::ErrStatus(
            "CAT_FRAMES; Argument %zu does not have expected type: expected "
            "%s, actual %s",
            i + 1,
            sqlite_utils::SqliteTypeToFriendlyString(SqlValue::Type::kBytes),
            sqlite_utils::SqliteTypeToFriendlyString(
                sqlite_utils::SqliteTypeToSqlValueType(
                    sqlite3_value_type(argv[i]))));
      }
      size += static_cast<size_t>(sqlite3_value_bytes(argv[i]));
    }

    if (size == 0) {
      out = SqlValue::Bytes("", 0u);
      return util::OkStatus();
    }

    uint8_t* dest = reinterpret_cast<uint8_t*>(malloc(size));

    if (dest == nullptr) {
      return base::ErrStatus("CAT_FRAMES; Out of memory");
    }

    out = SqlValue::Bytes(dest, size);
    destructors.bytes_destructor = free;

    for (size_t i = 0; i < argc; ++i) {
      size_t n = static_cast<size_t>(sqlite3_value_bytes(argv[i]));
      memcpy(dest, sqlite3_value_blob(argv[i]), n);
      dest += n;
    }

    return util::OkStatus();
  }
};

struct StackProfileCallsiteFunction : public SqlFunction {
  using Context = TraceStorage;
  static base::Status Run(TraceStorage* storage,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out,
                          Destructors& destructors) {
    PERFETTO_CHECK(argc == 1u);
    SqlValue value = sqlite_utils::SqliteValueToSqlValue(argv[0]);
    if (value.is_null()) {
      return util::OkStatus();
    }
    if (value.type != SqlValue::Type::kLong) {
      return base::ErrStatus(
          "STACK_PROFILE_CALLSITE; Argument 1 does not have expected type: "
          "expected "
          "%s, actual %s",
          sqlite_utils::SqliteTypeToFriendlyString(SqlValue::Type::kLong),
          sqlite_utils::SqliteTypeToFriendlyString(value.type));
    }

    if (value.AsLong() > std::numeric_limits<uint32_t>::max() ||
        !storage->stack_profile_callsite_table()
             .FindById(tables::StackProfileCallsiteTable::Id(
                 static_cast<uint32_t>(value.AsLong())))
             .has_value()) {
      return base::ErrStatus(
          "STACK_PROFILE_CALLSITE; callsite_id does not exist: %" PRId64,
          value.AsLong());
    }

    storage->stack_profile_callsite_table().FindById(
        tables::StackProfileCallsiteTable::Id(
            static_cast<uint32_t>(value.AsLong())));

    protozero::HeapBuffered<protos::pbzero::Stack> stack;

    stack->add_frames()->set_callsite_id(static_cast<uint32_t>(value.AsLong()));

    std::vector<uint8_t> src = stack.SerializeAsArray();
    void* dest = malloc(src.size());
    if (dest == nullptr) {
      return base::ErrStatus("STACK_PROFILE_CALLSITE; Out of memory");
    }
    memcpy(dest, src.data(), src.size());
    out = SqlValue::Bytes(dest, src.size());
    destructors.bytes_destructor = free;
    return util::OkStatus();
  }
};

struct StackProfileFramesFunction : public SqlFunction {
  using Context = TraceStorage;
  static base::Status Run(TraceStorage* storage,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out,
                          Destructors& destructors) {
    PERFETTO_CHECK(argc == 1u);
    SqlValue value = sqlite_utils::SqliteValueToSqlValue(argv[0]);
    if (value.type != SqlValue::Type::kLong) {
      return base::ErrStatus(
          "STACK_PROFILE_FRAME; Argument 1 does not have expected type: "
          "expected "
          "%s, actual %s",
          sqlite_utils::SqliteTypeToFriendlyString(SqlValue::Type::kLong),
          sqlite_utils::SqliteTypeToFriendlyString(value.type));
    }
    if (value.AsLong() > std::numeric_limits<uint32_t>::max() ||
        !storage->stack_profile_frame_table()
             .FindById(tables::StackProfileFrameTable::Id(
                 static_cast<uint32_t>(value.AsLong())))
             .has_value()) {
      return base::ErrStatus(
          "STACK_PROFILE_FRAME; frame_id does not exist: %" PRId64,
          value.AsLong());
    }

    protozero::HeapBuffered<protos::pbzero::Stack> stack;

    stack->add_frames()->set_frame_id(static_cast<uint32_t>(value.AsLong()));

    std::vector<uint8_t> src = stack.SerializeAsArray();
    void* dest = malloc(src.size());
    if (dest == nullptr) {
      return base::ErrStatus("STACK_PROFILE_FRAME; Out of memory");
    }
    memcpy(dest, src.data(), src.size());
    out = SqlValue::Bytes(dest, src.size());
    destructors.bytes_destructor = free;
    return util::OkStatus();
  }
};

struct ToFrameFunction : public SqlFunction {
  using Context = TraceStorage;
  static base::Status Run(TraceStorage*,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out,
                          Destructors& destructors) {
    PERFETTO_CHECK(argc == 1u);
    SqlValue value = sqlite_utils::SqliteValueToSqlValue(argv[0]);
    if (value.is_null()) {
      return util::OkStatus();
    }
    if (value.type != SqlValue::Type::kString) {
      return base::ErrStatus(
          "TO_FRAME; Argument 1 does not have expected type: "
          "expected "
          "%s, actual %s",
          sqlite_utils::SqliteTypeToFriendlyString(SqlValue::Type::kString),
          sqlite_utils::SqliteTypeToFriendlyString(value.type));
    }
    if (value.AsString() == nullptr) {
      return util::OkStatus();
    }

    protozero::HeapBuffered<protos::pbzero::Stack> stack;

    stack->add_frames()->set_name(value.AsString());

    std::vector<uint8_t> src = stack.SerializeAsArray();
    void* dest = malloc(src.size());
    if (dest == nullptr) {
      return base::ErrStatus("TO_FRAME; Out of memory");
    }
    memcpy(dest, src.data(), src.size());
    out = SqlValue::Bytes(dest, src.size());
    destructors.bytes_destructor = free;
    return util::OkStatus();
  }
};

template <typename Function>
static void WrapStep(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
  using AggregateState = typename Function::AggregateState;
  AggregateState** agg_state_ptr = reinterpret_cast<AggregateState**>(
      sqlite3_aggregate_context(ctx, sizeof(AggregateState*)));
  if (!agg_state_ptr) {
    sqlite3_result_error(ctx, "Failed to allocate aggregate context", -1);
    return;
  }

  if (!*agg_state_ptr) {
    std::unique_ptr<AggregateState> state;
    using Context = typename Function::Context;
    Context* ud = static_cast<Context*>(sqlite3_user_data(ctx));
    util::Status status = Function::CreateState(ud, argc, argv, state);
    if (!status.ok()) {
      sqlite3_result_error(ctx, status.c_message(), -1);
      return;
    }
    *agg_state_ptr = state.release();
  }
  (*agg_state_ptr)->Step(argc, argv);
}

template <typename Function>
static void WrapFinal(sqlite3_context* ctx) {
  using AggregateState = typename Function::AggregateState;
  AggregateState** agg_state_ptr =
      reinterpret_cast<AggregateState**>(sqlite3_aggregate_context(ctx, 0));

  if (!agg_state_ptr) {
    return;
  }

  std::unique_ptr<AggregateState> state(*agg_state_ptr);

  SqlValue value{};
  SqlFunction::Destructors destructors{};
  base::Status status = state->Final(value, destructors);
  if (!status.ok()) {
    sqlite3_result_error(ctx, status.c_message(), -1);
    return;
  }
  sqlite_utils::ReportSqlValue(ctx, value, destructors.string_destructor,
                               destructors.bytes_destructor);
}

template <typename Function>
static base::Status RegisterSqlAggregateFunction(
    sqlite3* db,
    const char* name,
    int argc,
    typename Function::Context* ctx,
    bool deterministic) {
  int flags = SQLITE_UTF8 | (deterministic ? SQLITE_DETERMINISTIC : 0);
  int ret = sqlite3_create_function_v2(db, name, argc, flags, ctx, nullptr,
                                       WrapStep<Function>, WrapFinal<Function>,
                                       nullptr);
  if (ret != SQLITE_OK) {
    return base::ErrStatus("Unable to register function with name %s", name);
  }
  return base::OkStatus();
}

class FlamegraphFunction : SqlFunction {
 public:
  using Context = TraceStorage;
  using AggregateState = FlamegraphFunction;
  static util::Status CreateState(TraceStorage*,
                                  int,
                                  sqlite3_value**,
                                  std::unique_ptr<FlamegraphFunction>& state) {
    state.reset(new FlamegraphFunction());
    return util::OkStatus();
  }
  util::Status Step(int argc, sqlite3_value** argv) {
    PERFETTO_CHECK(argc == 2u);
    SqlValue stack = sqlite_utils::SqliteValueToSqlValue(argv[0]);
    SqlValue value = sqlite_utils::SqliteValueToSqlValue(argv[1]);
    if (stack.type != SqlValue::Type::kBytes) {
      return base::ErrStatus(
          "FLAMEGRAPH; Argument 1 does not have expected type: "
          "expected "
          "%s, actual %s",
          sqlite_utils::SqliteTypeToFriendlyString(SqlValue::Type::kBytes),
          sqlite_utils::SqliteTypeToFriendlyString(stack.type));
    }
    if (value.type != SqlValue::Type::kLong) {
      return base::ErrStatus(
          "FLAMEGRAPH; Argument 2 does not have expected type: "
          "expected "
          "%s, actual %s",
          sqlite_utils::SqliteTypeToFriendlyString(SqlValue::Type::kLong),
          sqlite_utils::SqliteTypeToFriendlyString(value.type));
    }

    protos::pbzero::Stack_Decoder stack_dec(
        reinterpret_cast<const uint8_t*>(stack.bytes_value), stack.bytes_count);
    Node* node = &root_;
    for (auto it = stack_dec.frames(); it; ++it) {
      protos::pbzero::Frame_Decoder frame(it->data(), it->size());
      if (frame.has_name()) {
        node = &node->children[frame.name().ToStdString()];
      }  // TODO: Others
    }
    // TODO: Support multiple sizes
    node->values.resize(1);
    node->values[0] += static_cast<uint64_t>(value.AsLong());

    return util::OkStatus();
  }

  util::Status Final(SqlValue& out, Destructors& destructors) {
    protozero::HeapBuffered<protos::pbzero::FlamegraphData> flamegraph;
    AddChildren(root_, *flamegraph->set_root());

    std::vector<uint8_t> src = flamegraph.SerializeAsArray();
    void* dest = malloc(src.size());
    if (dest == nullptr) {
      return base::ErrStatus("FLAMEGRAPH; Out of memory");
    }
    memcpy(dest, src.data(), src.size());
    out = SqlValue::Bytes(dest, src.size());
    destructors.bytes_destructor = free;
    return util::OkStatus();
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
      for (uint64_t value : entry.second.values) {
        n->add_self_values(value);
      }
      AddChildren(entry.second, *n);
    }
  }

  Node root_;
};

}  // namespace

base::Status PprofFunctions::Register(sqlite3* db,
                                      TraceProcessorContext* context) {
  RETURN_IF_ERROR(PerfProfileFunction::Register(
      db, MakeUnique<PerfProfileFunction>(
              context, "EXPERIMENTAL_ANNOTATED_PERF_PROFILE", true)));
  RETURN_IF_ERROR(PerfProfileFunction::Register(
      db, MakeUnique<PerfProfileFunction>(context, "EXPERIMENTAL_PERF_PROFILE",
                                          false)));

  RETURN_IF_ERROR(ProfileFunction::Register(
      db, MakeUnique<ProfileFunction>(context, "EXPERIMENTAL_ANNOTATED_PROFILE",
                                      true)));
  RETURN_IF_ERROR(ProfileFunction::Register(
      db, MakeUnique<ProfileFunction>(context, "EXPERIMENTAL_PROFILE", false)));

  RETURN_IF_ERROR(RegisterSqlFunction<CatFramesFunction>(
      db, "CAT_FRAMES", -1, context->storage.get()));
  RETURN_IF_ERROR(RegisterSqlFunction<StackProfileFramesFunction>(
      db, "STACK_PROFILE_FRAME", 1, context->storage.get()));
  RETURN_IF_ERROR(RegisterSqlFunction<ToFrameFunction>(db, "TO_FRAME", 1,
                                                       context->storage.get()));
  RETURN_IF_ERROR(RegisterSqlFunction<StackProfileCallsiteFunction>(
      db, "STACK_PROFILE_CALLSITE", 1, context->storage.get()));

  RETURN_IF_ERROR(RegisterSqlAggregateFunction<FlamegraphFunction>(
      db, "FLAMEGRAPH", 2, context->storage.get(), true));

  return util::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
