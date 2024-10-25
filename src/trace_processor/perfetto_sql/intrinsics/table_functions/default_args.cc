/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/default_args.h"
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/protozero/proto_utils.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/importers/proto/winscope/winscope.descriptor.h"
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_engine.h"
#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/tables_py.h"
#include "src/trace_processor/tables/android_tables_py.h"
#include "src/trace_processor/tables/metadata_tables_py.h"
#include "src/trace_processor/tables/winscope_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/types/variadic.h"
#include "src/trace_processor/util/descriptors.h"

namespace perfetto::trace_processor {
namespace tables {
DefaultArgTable::~DefaultArgTable() = default;
}  // namespace tables

namespace {
using Row = tables::DefaultArgTable::Row;
using Id = StringPool::Id;
struct DefaultArg {
  Variadic variadic_value;
  std::vector<Id> child_keys;
  bool is_repeated;
  Id flat_key;
};

std::string GetProtoName(const std::string& table_name) {
  std::string proto_name;
  if (table_name == tables::SurfaceFlingerLayerTable::Name()) {
    proto_name = ".perfetto.protos.LayerProto";
  }
  if (table_name == tables::SurfaceFlingerLayersSnapshotTable::Name()) {
    proto_name = ".perfetto.protos.LayersSnapshotProto";
  }
  if (table_name == tables::SurfaceFlingerTransactionsTable::Name()) {
    proto_name = ".perfetto.protos.TransactionTraceEntry";
  }
  if (table_name == tables::WindowManagerShellTransitionsTable::Name()) {
    proto_name = ".perfetto.protos.ShellTransition";
  }
  if (table_name == tables::InputMethodClientsTable::Name()) {
    proto_name = ".perfetto.protos.InputMethodClientsTraceProto";
  }
  if (table_name == tables::InputMethodManagerServiceTable::Name()) {
    proto_name = ".perfetto.protos.InputMethodManagerServiceTraceProto";
  }
  if (table_name == tables::InputMethodServiceTable::Name()) {
    proto_name = ".perfetto.protos.InputMethodServiceTraceProto";
  }
  if (table_name == tables::ViewCaptureTable::Name()) {
    proto_name = ".perfetto.protos.ViewCapture";
  }
  if (table_name == tables::WindowManagerTable::Name()) {
    proto_name = ".perfetto.protos.WindowManagerTraceEntry";
  }
  if (table_name == tables::AndroidKeyEventsTable::Name()) {
    proto_name = ".perfetto.protos.AndroidKeyEvent";
  }
  if (table_name == tables::AndroidMotionEventsTable::Name()) {
    proto_name = ".perfetto.protos.AndroidMotionEvent";
  }
  if (table_name == tables::AndroidInputEventDispatchTable::Name()) {
    proto_name = ".perfetto.protos.AndroidWindowInputDispatchEvent";
  }
  return proto_name;
}

std::optional<std::vector<uint32_t>> GetAllowedFields(
    const std::string& table_name) {
  if (table_name == tables::SurfaceFlingerLayersSnapshotTable::Name()) {
    return std::vector<uint32_t>({1, 2, 4, 5, 6, 7, 8});
  }
  return std::nullopt;
}

std::unordered_set<int64_t> GetArgSetIds(const Table& static_table) {
  std::unordered_set<int64_t> arg_set_ids;
  const auto& col_index = static_table.ColumnIdxFromName("arg_set_id");
  if (!col_index.has_value()) {
    return arg_set_ids;
  }
  for (auto it = static_table.IterateRows(); it; ++it) {
    const auto& arg_set_id = it.Get(col_index.value()).AsLong();
    if (arg_set_ids.count(arg_set_id) > 0) {
      continue;
    }
    arg_set_ids.insert(arg_set_id);
  }
  return arg_set_ids;
}

Variadic GetDefaultValue(const FieldDescriptor& field,
                         StringPool& string_pool) {
  using FieldDescriptorProto = protos::pbzero::FieldDescriptorProto;
  if (field.is_repeated()) {
    return Variadic::Null();
  }
  switch (field.type()) {
    case FieldDescriptorProto::TYPE_INT32:
    case FieldDescriptorProto::TYPE_SFIXED32:
    case FieldDescriptorProto::TYPE_ENUM:
      return Variadic::Integer(static_cast<int32_t>(0));
    case FieldDescriptorProto::TYPE_SINT32:
      return Variadic::Integer(
          protozero::proto_utils::ZigZagDecode(static_cast<uint32_t>(0)));
    case FieldDescriptorProto::TYPE_INT64:
    case FieldDescriptorProto::TYPE_SFIXED64:
      return Variadic::Integer(static_cast<int64_t>(0));
    case FieldDescriptorProto::TYPE_SINT64:
      return Variadic::Integer(
          protozero::proto_utils::ZigZagDecode(static_cast<uint64_t>(0)));
    case FieldDescriptorProto::TYPE_UINT32:
    case FieldDescriptorProto::TYPE_FIXED32:
      return Variadic::UnsignedInteger(static_cast<uint32_t>(0));
    case FieldDescriptorProto::TYPE_UINT64:
    case FieldDescriptorProto::TYPE_FIXED64:
      return Variadic::UnsignedInteger(static_cast<uint64_t>(0));
    case FieldDescriptorProto::TYPE_BOOL:
      return Variadic::Boolean(false);
    case FieldDescriptorProto::TYPE_FLOAT:
    case FieldDescriptorProto::TYPE_DOUBLE:
      return Variadic::Real(0);
    case FieldDescriptorProto::TYPE_BYTES:
      return Variadic::String(string_pool.InternString(base::StringView("")));
    case FieldDescriptorProto::TYPE_STRING:
    default:
      return Variadic::Null();
  }
}

std::unordered_map<Id, DefaultArg> GetDefaultArgsForProto(
    DescriptorPool descriptor_pool,
    StringPool& string_pool,
    const std::string& proto_name,
    const Id& key_prefix,
    const Id& flat_key_prefix,
    const std::optional<std::vector<uint32_t>> allowed_fields) {
  std::unordered_map<Id, DefaultArg> args;
  const std::string joiner = ".";
  std::optional<uint32_t> idx = descriptor_pool.FindDescriptorIdx(proto_name);
  if (!idx) {
    fprintf(stderr, "Failed to find proto descriptor %s", proto_name.c_str());
  }
  const auto& descriptor = descriptor_pool.descriptors()[*idx];
  const std::unordered_map<uint32_t, FieldDescriptor>& fields =
      descriptor.fields();
  for (const auto& [id, field] : fields) {
    bool is_allowed =
        field.is_extension() || !allowed_fields.has_value() ||
        std::find(allowed_fields.value().begin(), allowed_fields.value().end(),
                  field.number()) != allowed_fields.value().end();
    if (!is_allowed) {
      continue;
    }
    DefaultArg arg;
    arg.is_repeated = field.is_repeated();
    arg.variadic_value = GetDefaultValue(field, string_pool);
    std::string flat_key =
        string_pool.Get(flat_key_prefix).data() + field.name();
    std::string key = string_pool.Get(key_prefix).data() + field.name();
    arg.flat_key = string_pool.InternString(base::StringView(flat_key));
    const Id& key_id = string_pool.InternString(base::StringView(key));

    if (field.type() == protos::pbzero::FieldDescriptorProto::TYPE_MESSAGE) {
      const auto& child_args = GetDefaultArgsForProto(
          descriptor_pool, string_pool, field.resolved_type_name(),
          string_pool.InternString(
              base::StringView(key + (arg.is_repeated ? "[0]" : "") + joiner)),
          string_pool.InternString(base::StringView(flat_key + joiner)),
          std::nullopt);
      for (const auto& [child_key_id, child_arg] : child_args) {
        arg.child_keys.emplace_back(child_key_id);
        args.emplace(child_key_id, child_arg);
      }
    }
    args.emplace(key_id, arg);
  }
  return args;
}

void RemoveArgKeys(const Id& key_id,
                   std::unordered_map<Id, DefaultArg>& defaults_map,
                   bool remove_children) {
  if (auto it = defaults_map.find(key_id); it != defaults_map.end()) {
    const auto& val = it->second;
    if (remove_children) {
      for (auto& child_key_id : val.child_keys) {
        RemoveArgKeys(child_key_id, defaults_map, remove_children);
      }
    }
    defaults_map.erase(key_id);
  }
}

std::unordered_map<Id, DefaultArg> GetDefaultsForArgSet(
    std::unordered_map<Id, DefaultArg> defaults_for_arg_set,
    const Table& arg_table,
    const Query& q,
    uint32_t key_col_index,
    StringPool& string_pool,
    bool log) {
  for (auto it = arg_table.QueryToIterator(q); it; ++it) {
    std::string arg_key =
        static_cast<std::string>(it.Get(key_col_index).AsString());
    const Id& arg_key_id = string_pool.InternString(base::StringView(arg_key));
    RemoveArgKeys(arg_key_id, defaults_for_arg_set, true);
  }

  std::vector<Id> remove_discarding_children;
  std::vector<Id> remove_keeping_children;
  for (const auto& [key_id, default_arg] : defaults_for_arg_set) {
    bool all_default_children_present = true;
    for (const auto& child_key_id : default_arg.child_keys) {
      if (auto it = (&defaults_for_arg_set)->find(child_key_id);
          it != (&defaults_for_arg_set)->end()) {
        // if (default_arg.is_repeated) {
        //   if (log) fprintf(stderr, "Found %s \n",
        //           string_pool.Get(child_key_id).data());
        //   if (log) fprintf(stderr, "Removing %s only (repeated) \n",
        //           string_pool.Get(key_id).data());
        //   remove_keeping_children.emplace_back(key_id);
        // }
        continue;
      }
      all_default_children_present = false;
      if (!default_arg.is_repeated) {
        if (log)
          fprintf(stderr, "Removing %s only (solo) \n",
                  string_pool.Get(key_id).data());
        remove_keeping_children.emplace_back(key_id);
        break;
      }
    }
    if (all_default_children_present && default_arg.is_repeated) {
      for (const auto& child_key_id : default_arg.child_keys) {
        remove_discarding_children.emplace_back(child_key_id);
      }
    }
  }
  for (const auto& key_id : remove_discarding_children) {
    RemoveArgKeys(key_id, defaults_for_arg_set, true);
  }
  for (const auto& key_id : remove_keeping_children) {
    RemoveArgKeys(key_id, defaults_for_arg_set, false);
  }

  remove_keeping_children.clear();
  for (const auto& [key_id, default_arg] : defaults_for_arg_set) {
    for (const auto& child_key_id : default_arg.child_keys) {
      if (auto it = (&defaults_for_arg_set)->find(child_key_id);
          it != (&defaults_for_arg_set)->end()) {
        if (default_arg.is_repeated) {
          if (log)
            fprintf(stderr, "Found %s \n",
                    string_pool.Get(child_key_id).data());
          if (log)
            fprintf(stderr, "Removing %s only (repeated) \n",
                    string_pool.Get(key_id).data());
          remove_keeping_children.emplace_back(key_id);
        }
        continue;
      }
    }
  }
  for (const auto& key_id : remove_keeping_children) {
    RemoveArgKeys(key_id, defaults_for_arg_set, false);
  }

  return defaults_for_arg_set;
}

std::vector<Row> GetRows(const Table& arg_table,
                         std::unordered_set<int64_t> arg_set_ids,
                         std::unordered_map<Id, DefaultArg> default_args,
                         StringPool& string_pool) {
  std::vector<Row> rows;
  const auto& arg_set_id_col_index = arg_table.ColumnIdxFromName("arg_set_id");
  const auto& key_col_index = arg_table.ColumnIdxFromName("key");
  if (!arg_set_id_col_index.has_value() || !key_col_index.has_value()) {
    return rows;
  }

  for (const auto& arg_set_id : arg_set_ids) {
    Query q;
    std::vector<Constraint> constraints;
    Constraint c = {arg_set_id_col_index.value(), FilterOp::kEq,
                    SqlValue::Long(arg_set_id)};
    constraints.emplace_back(c);
    q.constraints = constraints;

    auto defaults_for_arg_set =
        GetDefaultsForArgSet(default_args, arg_table, q, key_col_index.value(),
                             string_pool, arg_set_id == 1);

    for (const auto& [key_id, default_arg] : defaults_for_arg_set) {
      Row row;
      row.arg_set_id = static_cast<uint32_t>(arg_set_id);
      row.key = key_id;
      row.flat_key = default_arg.flat_key;
      row.value_type = string_pool.InternString(base::StringView(
          Variadic::kTypeNames[default_arg.variadic_value.type]));
      switch (default_arg.variadic_value.type) {
        case Variadic::Type::kInt:
          row.int_value = default_arg.variadic_value.int_value;
          break;
        case Variadic::Type::kUint:
          row.int_value = default_arg.variadic_value.uint_value;
          break;
        case Variadic::Type::kString:
          row.string_value = default_arg.variadic_value.string_value;
          break;
        case Variadic::Type::kReal:
          row.real_value = default_arg.variadic_value.real_value;
          break;
        case Variadic::Type::kBool:
          row.int_value = default_arg.variadic_value.bool_value;
          break;
        case Variadic::Type::kPointer:
        case Variadic::Type::kJson:
        case Variadic::Type::kNull:
          break;
      }
      rows.emplace_back(row);
    }
  }
  return rows;
}
}  // namespace

DefaultArgs::DefaultArgs(TraceProcessorContext* context,
                         StringPool* string_pool,
                         PerfettoSqlEngine* engine)
    : context_(context), string_pool_(string_pool), engine_(engine) {}

base::StatusOr<std::unique_ptr<Table>> DefaultArgs::ComputeTable(
    const std::vector<SqlValue>& arguments) {
  PERFETTO_CHECK(arguments.size() == 1);
  if (arguments[0].type != SqlValue::kString) {
    return base::ErrStatus("default_args takes table name as a string.");
  }
  std::string table_name = arguments[0].AsString();

  const Table* static_table = engine_->GetStaticTableOrNull(table_name);
  if (!static_table) {
    return base::ErrStatus("Failed to find %s table.", table_name.c_str());
  }

  std::string proto_name = GetProtoName(table_name);
  if (proto_name.size() == 0) {
    return base::ErrStatus("%s table does not have proto descriptor.",
                           table_name.c_str());
  }

  const Table* arg_table =
      engine_->GetStaticTableOrNull(tables::ArgTable::Name());
  if (!arg_table) {
    return base::ErrStatus("Failed to find arg table.");
  }

  auto& descriptor_pool = *(context_->descriptor_pool_);
  descriptor_pool.AddFromFileDescriptorSet(kWinscopeDescriptor.data(),
                                           kWinscopeDescriptor.size());

  auto arg_set_ids = GetArgSetIds(*static_table);
  auto default_args =
      GetDefaultArgsForProto(descriptor_pool, *string_pool_, proto_name,
                             string_pool_->InternString(base::StringView("")),
                             string_pool_->InternString(base::StringView("")),
                             GetAllowedFields(table_name));

  auto table = std::make_unique<tables::DefaultArgTable>(string_pool_);
  for (const auto& row :
       GetRows(*arg_table, arg_set_ids, default_args, *string_pool_)) {
    table->Insert(row);
  }
  return std::unique_ptr<Table>(std::move(table));
}

Table::Schema DefaultArgs::CreateSchema() {
  return tables::DefaultArgTable::ComputeStaticSchema();
}

std::string DefaultArgs::TableName() {
  return tables::DefaultArgTable::Name();
}

uint32_t DefaultArgs::EstimateRowCount() {
  // 50 defaults per 100 elements per 100 entries
  return 500000;
}
}  // namespace perfetto::trace_processor
