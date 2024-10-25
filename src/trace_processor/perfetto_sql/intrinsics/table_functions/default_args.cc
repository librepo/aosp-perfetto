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
  bool is_repeated_field;
  bool is_nested_field;
  int32_t number_of_repeats = 0;
  std::unordered_map<Id, std::vector<int32_t>> repeated_parent_keys;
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
  const auto& col_idx = static_table.ColumnIdxFromName("arg_set_id");
  if (!col_idx.has_value()) {
    return arg_set_ids;
  }
  for (auto it = static_table.IterateRows(); it; ++it) {
    const auto& asi = it.Get(col_idx.value()).AsLong();
    if (arg_set_ids.count(asi) > 0) {
      continue;
    }
    arg_set_ids.insert(asi);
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
    const Id& flat_key_prefix,
    const std::optional<std::vector<uint32_t>> allowed_fields,
    std::vector<Id> repeated_parent_keys) {
  std::unordered_map<Id, DefaultArg> args;
  const std::string joiner = ".";
  std::optional<uint32_t> idx = descriptor_pool.FindDescriptorIdx(proto_name);
  if (!idx) {
    fprintf(stderr, "Failed to find proto descriptor %s \n",
            proto_name.c_str());
    return args;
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
    arg.is_repeated_field = field.is_repeated();
    arg.variadic_value = GetDefaultValue(field, string_pool);
    std::string prefix_str = string_pool.Get(flat_key_prefix).data();
    std::string flat_key = prefix_str + field.name();
    const Id& flat_key_id =
        string_pool.InternString(base::StringView(flat_key));
    arg.is_nested_field = prefix_str.size() > 0;
    for (auto parent : repeated_parent_keys) {
      std::vector<int32_t> empty_arr = {};
      arg.repeated_parent_keys.emplace(parent, empty_arr);
    }

    auto next_repeated_keys = repeated_parent_keys;
    if (arg.is_repeated_field) {
      next_repeated_keys.emplace_back(flat_key_id);
    }

    if (field.type() == protos::pbzero::FieldDescriptorProto::TYPE_MESSAGE) {
      const auto& child_args = GetDefaultArgsForProto(
          descriptor_pool, string_pool, field.resolved_type_name(),
          string_pool.InternString(base::StringView(flat_key + joiner)),
          std::nullopt, next_repeated_keys);
      for (const auto& [child_key_id, child_arg] : child_args) {
        arg.child_keys.emplace_back(child_key_id);
        args.emplace(child_key_id, child_arg);
      }
    }
    args.emplace(flat_key_id, arg);
  }
  return args;
}

void RemoveArgKeys(const Id& key_id,
                   std::unordered_map<Id, DefaultArg>& defaults,
                   bool remove_children) {
  if (auto it = defaults.find(key_id); it != defaults.end()) {
    const auto& val = it->second;
    if (remove_children) {
      for (auto& child_key : val.child_keys) {
        RemoveArgKeys(child_key, defaults, remove_children);
      }
    }
    defaults.erase(key_id);
  }
}

std::unordered_map<Id, DefaultArg> GetDefaultsForArgSet(
    std::unordered_map<Id, DefaultArg> defaults,
    const Table& arg_table,
    const Query& q,
    uint32_t key_col_idx,
    StringPool& string_pool) {
  const auto& flat_key_col_idx = arg_table.ColumnIdxFromName("flat_key");
  // remove defaults based on args present in table
  for (auto it = arg_table.QueryToIterator(q); it; ++it) {
    std::string arg_key =
        static_cast<std::string>(it.Get(key_col_idx).AsString());
    std::string flat_key = it.Get(flat_key_col_idx.value()).AsString();
    const auto& flat_key_id =
        string_pool.InternString(base::StringView(flat_key));

    if (arg_key == flat_key) {
      // non-repeated field a is set -> remove default a + child defaults of a
      RemoveArgKeys(flat_key_id, defaults, true);
    }

    DefaultArg& val = defaults[flat_key_id];
    if (val.child_keys.empty()) {
      // field a[0] is set -> remove default for a, leave children
      RemoveArgKeys(flat_key_id, defaults, false);
    } else {
      for (const Id& child_id : val.child_keys) {
        DefaultArg& child_val = defaults[child_id];
        auto index = arg_key.find("[");
        std::string parent_key = arg_key.substr(0, index);
        fprintf(stderr, "%s \n", parent_key.c_str());
        child_val
            .repeated_parent_keys[string_pool.InternString(
                base::StringView(parent_key))]
            .emplace_back(val.number_of_repeats);
      }
    }
    val.number_of_repeats++;
  }

  // adjust defaults for repeated fields
  std::vector<Id> remove_discarding_children;
  std::vector<Id> remove_keeping_children;
  for (const auto& [key_id, default_arg] : defaults) {
    bool all_default_children_present = true;
    for (const auto& child_key : default_arg.child_keys) {
      if (defaults.count(child_key) > 0) {
        continue;
      }
      if (!default_arg.is_repeated_field) {
        // a.b is set -> remove default for a
        remove_keeping_children.emplace_back(key_id);
        break;
      }
      all_default_children_present = false;
    }

    if (all_default_children_present && default_arg.is_repeated_field) {
      for (const auto& child_key : default_arg.child_keys) {
        // a is default -> remove child defaults of a
        remove_discarding_children.emplace_back(child_key);
      }
    }
  }

  for (const auto& key_id : remove_discarding_children) {
    RemoveArgKeys(key_id, defaults, true);
  }
  for (const auto& key_id : remove_keeping_children) {
    RemoveArgKeys(key_id, defaults, false);
  }

  return defaults;
}

Row MakeRow(const uint32_t& asi,
            const Id& key_id,
            const Id& flat_key_id,
            const DefaultArg& default_arg,
            StringPool& string_pool) {
  Row row;
  row.arg_set_id = asi;
  row.key = key_id;
  row.flat_key = flat_key_id;
  row.value_type = string_pool.InternString(
      base::StringView(Variadic::kTypeNames[default_arg.variadic_value.type]));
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
  return row;
}

std::vector<Row> MakeRows(const Table& arg_table,
                          std::unordered_set<int64_t> arg_set_ids,
                          std::unordered_map<Id, DefaultArg> default_args,
                          StringPool& string_pool) {
  std::vector<Row> rows;
  const auto& asi_col_idx = arg_table.ColumnIdxFromName("arg_set_id");
  const auto& key_col_idx = arg_table.ColumnIdxFromName("key");
  if (!asi_col_idx.has_value() || !key_col_idx.has_value()) {
    return rows;
  }

  for (const auto& asi : arg_set_ids) {
    Query q;
    Constraint c = {asi_col_idx.value(), FilterOp::kEq, SqlValue::Long(asi)};
    std::vector<Constraint> constraints = {c};
    q.constraints = constraints;
    Order o = {key_col_idx.value()};
    std::vector<Order> orders = {o};
    q.orders = orders;

    auto defaults = GetDefaultsForArgSet(default_args, arg_table, q,
                                         key_col_idx.value(), string_pool);

    for (const auto& [flat_key_id, default_arg] : defaults) {
      if (default_arg.repeated_parent_keys.empty()) {
        Row row = MakeRow(static_cast<uint32_t>(asi), flat_key_id, flat_key_id,
                          default_arg, string_pool);
        rows.emplace_back(row);
      } else {
        for (auto [parent_id, iters_with_default] :
             default_arg.repeated_parent_keys) {
          for (auto i : iters_with_default) {
            std::string flat_key = string_pool.Get(flat_key_id).data();
            std::string parent_key = string_pool.Get(parent_id).data();
            auto index = flat_key.find(parent_key);
            std::string joiner = "[" + std::to_string(i) + "]";
            std::string key =
                flat_key.insert(index + parent_key.length(), joiner);
            Row row = MakeRow(static_cast<uint32_t>(asi),
                              string_pool.InternString(base::StringView(key)),
                              flat_key_id, default_arg, string_pool);
            rows.emplace_back(row);
          }
        }
      }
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
  auto empty_str = string_pool_->InternString(base::StringView(""));
  auto default_args =
      GetDefaultArgsForProto(descriptor_pool, *string_pool_, proto_name,
                             empty_str, GetAllowedFields(table_name), {});

  auto table = std::make_unique<tables::DefaultArgTable>(string_pool_);
  for (const auto& row :
       MakeRows(*arg_table, arg_set_ids, default_args, *string_pool_)) {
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
