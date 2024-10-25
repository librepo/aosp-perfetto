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
#include <cstdint>
#include <optional>
#include <string>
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
#include "src/trace_processor/types/variadic.h"
#include "src/trace_processor/util/descriptors.h"

namespace perfetto::trace_processor {
namespace tables {
DefaultArgTable::~DefaultArgTable() = default;
}  // namespace tables

namespace {
using Row = tables::DefaultArgTable::Row;
using Id = StringPool::Id;
struct ArgInfo {
  Variadic default_value;
  std::vector<Id> child_keys;
  std::vector<Id> parent_keys;
  Id field_name;
  bool is_repeated_field;
  std::unordered_set<int32_t> non_default_instances;
  std::vector<std::unordered_map<Id, int32_t>>
      non_default_repeated_parent_instances;
  std::vector<std::unordered_map<Id, int32_t>>
      default_repeated_parent_instances;
  bool show_default = true;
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

std::unordered_map<Id, ArgInfo> GetArgInfoForProto(
    DescriptorPool descriptor_pool,
    StringPool& string_pool,
    const std::string& proto_name,
    const Id& flat_key_prefix,
    const std::optional<std::vector<uint32_t>> allowed_fields,
    std::vector<Id>& parent_keys) {
  std::unordered_map<Id, ArgInfo> args;
  const std::string& joiner = ".";
  const std::optional<uint32_t>& idx =
      descriptor_pool.FindDescriptorIdx(proto_name);
  if (!idx) {
    fprintf(stderr, "Failed to find proto descriptor %s \n",
            proto_name.c_str());
    return args;
  }
  const auto& descriptor = descriptor_pool.descriptors()[idx.value()];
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
    ArgInfo arg;
    arg.is_repeated_field = field.is_repeated();
    arg.default_value = GetDefaultValue(field, string_pool);
    arg.field_name = string_pool.InternString(base::StringView(field.name()));
    const std::string& prefix_str = string_pool.Get(flat_key_prefix).data();
    const std::string& flat_key = prefix_str + field.name();
    const Id& flat_key_id =
        string_pool.InternString(base::StringView(flat_key));
    for (auto parent : parent_keys) {
      arg.parent_keys.emplace_back(parent);
    }

    auto inner_parent_keys = parent_keys;
    inner_parent_keys.emplace_back(flat_key_id);

    if (field.type() == protos::pbzero::FieldDescriptorProto::TYPE_MESSAGE) {
      const auto& child_args = GetArgInfoForProto(
          descriptor_pool, string_pool, field.resolved_type_name(),
          string_pool.InternString(base::StringView(flat_key + joiner)),
          std::nullopt, inner_parent_keys);
      for (const auto& [child_key_id, child_arg] : child_args) {
        arg.child_keys.emplace_back(child_key_id);
        args.emplace(child_key_id, child_arg);
      }
    }
    args.emplace(flat_key_id, arg);
  }
  return args;
}

std::optional<ArgInfo*> FindInMap(const Id& key_id,
                                  std::unordered_map<Id, ArgInfo>& defaults) {
  if (auto it = defaults.find(key_id); it != defaults.end()) {
    auto& val = it->second;
    return &val;
  }
  return std::nullopt;
}

void RemoveArgKeys(const Id& key_id,
                   std::unordered_map<Id, ArgInfo>& defaults,
                   bool remove_children) {
  const auto& existing_opt = FindInMap(key_id, defaults);
  if (existing_opt.has_value()) {
    if (remove_children) {
      for (const auto& child_key : existing_opt.value()->child_keys) {
        RemoveArgKeys(child_key, defaults, remove_children);
      }
    }
    defaults.erase(key_id);
  }
}

std::unordered_map<Id, ArgInfo> GetArgsForArgSet(
    std::unordered_map<Id, ArgInfo> defaults,
    const Table& arg_table,
    const Query& q,
    uint32_t key_col_idx,
    StringPool& string_pool) {
  const auto& flat_key_col_idx = arg_table.ColumnIdxFromName("flat_key");

  // add repeated parent combinations present in args table to defaults
  for (auto it = arg_table.QueryToIterator(q); it; ++it) {
    std::string arg_key =
        static_cast<std::string>(it.Get(key_col_idx).AsString());
    const auto& flat_key_id = string_pool.InternString(
        base::StringView(it.Get(flat_key_col_idx.value()).AsString()));

    auto arg_opt = FindInMap(flat_key_id, defaults);
    const auto& arg = arg_opt.value();

    std::string remaining_key = arg_key;
    auto index = remaining_key.find_last_of("[");
    std::unordered_map<Id, int32_t> repeated_parents;
    while (remaining_key.size() > 0 && index != std::string::npos) {
      std::string parent_key = remaining_key.substr(0, index);
      const Id parent_key_id =
          string_pool.InternString(base::StringView(parent_key));
      const auto& parent_arg_opt = FindInMap(parent_key_id, defaults);
      if (parent_arg_opt.has_value()) {
        auto& parent = parent_arg_opt.value();
        parent->show_default = false;
        auto closing_index = remaining_key.find_last_of("]");
        const auto& instance =
            std::stoi(remaining_key.substr(index + 1, closing_index));
        parent->non_default_instances.insert(instance);
        repeated_parents.emplace(parent_key_id, instance);
      }

      remaining_key = parent_key;
      index = remaining_key.find_last_of("[");
    }
    arg->non_default_repeated_parent_instances.emplace_back(repeated_parents);
  }

  // add default repeated parent combinations based on those not present in
  // table
  for (auto& [key_id, arg] : defaults) {
    std::unordered_map<Id, std::unordered_set<int32_t>> all_parent_instances;
    for (auto& parent_key : arg.parent_keys) {
      const auto& parent_arg = defaults[parent_key];
      if (parent_arg.is_repeated_field) {
        all_parent_instances.emplace(parent_key,
                                     parent_arg.non_default_instances);
      }
    }
    std::vector<std::unordered_map<Id, int32_t>> combos;
    for (auto& [parent_id, all_instances] : all_parent_instances) {
      if (combos.empty()) {
        for (auto& instance : all_instances) {
          std::unordered_map<Id, int32_t> combo;
          combo.emplace(parent_id, instance);
          combos.emplace_back(combo);
        }
      } else {
        for (auto& existing_combo : combos) {
          for (int i = 0; i < static_cast<int>(all_instances.size()); i++) {
            if (i == 0) {
              existing_combo.emplace(parent_id, *all_instances.find(i));
            } else {
              auto new_combo = existing_combo;
              new_combo.emplace(parent_id, *all_instances.find(i));
              combos.emplace_back(new_combo);
            }
          }
        }
      }
    }
    for (auto& combo : combos) {
      bool combo_in_args =
          std::any_of(arg.non_default_repeated_parent_instances.begin(),
                      arg.non_default_repeated_parent_instances.end(),
                      [&combo](std::unordered_map<Id, int32_t> m) {
                        for (auto& [key, val] : m) {
                          if (combo[key] != val) {
                            return false;
                          }
                        }
                        return true;
                      });
      if (combo_in_args) {
        continue;
      }
      arg.default_repeated_parent_instances.emplace_back(combo);
    }
  }

  // remove defaults based on args present in table
  for (auto it = arg_table.QueryToIterator(q); it; ++it) {
    std::string flat_key = it.Get(flat_key_col_idx.value()).AsString();
    const auto& flat_key_id =
        string_pool.InternString(base::StringView(flat_key));

    auto arg_opt = FindInMap(flat_key_id, defaults);
    if (!arg_opt.has_value())
      continue;
    const auto& arg = arg_opt.value();

    std::string full_key =
        static_cast<std::string>(it.Get(key_col_idx).AsString());
    if (full_key == flat_key) {
      // non-repeated field a is set -> remove default a + child defaults of a
      RemoveArgKeys(flat_key_id, defaults, true);
    } else if (arg->is_repeated_field && arg->child_keys.empty()) {
      // field a[0] is set -> remove default for a
      RemoveArgKeys(flat_key_id, defaults, false);
    } else {
    }
  }

  std::vector<Id> remove_keeping_children;
  for (const auto& [key_id, arg_info] : defaults) {
    for (const auto& child_key : arg_info.child_keys) {
      if (defaults.count(child_key) > 0) {
        continue;
      }
      // a.b is set -> hide default for a
      remove_keeping_children.emplace_back(key_id);
      break;
    }
  }
  for (const auto& key_id : remove_keeping_children) {
    RemoveArgKeys(key_id, defaults, false);
  }

  return defaults;
}

std::vector<Id> MakeKeys(const Id& flat_key_id,
                         std::unordered_map<Id, ArgInfo> defaults,
                         StringPool& string_pool) {
  std::vector<Id> keys;
  ArgInfo& arg = defaults[flat_key_id];

  bool all_parents_flat = true;
  for (const auto& parent : arg.parent_keys) {
    if (defaults[parent].is_repeated_field) {
      all_parents_flat = false;
      break;
    }
  }
  if (all_parents_flat) {
    keys.emplace_back(flat_key_id);
    return keys;
  }

  const std::string& joiner = ".";
  for (auto& default_repeated_parents : arg.default_repeated_parent_instances) {
    const char* field_name = string_pool.Get(arg.field_name).data();
    std::string full_key = "";
    for (const auto& parent_key_id : arg.parent_keys) {
      const auto& parent_arg_opt = FindInMap(parent_key_id, defaults);
      const auto& parent_arg = parent_arg_opt.value();
      std::string parent_field_name =
          string_pool.Get(parent_arg->field_name).c_str();

      if (parent_arg->is_repeated_field) {
        const auto& instance = default_repeated_parents[parent_key_id];
        parent_field_name += "[" + std::to_string(instance) + "]";
      }
      full_key += parent_field_name + joiner;
    }
    full_key += field_name;
    keys.emplace_back(string_pool.InternString(base::StringView(full_key)));
  }

  return keys;
}

Row MakeRow(const uint32_t& asi,
            const Id& key_id,
            const Id& flat_key_id,
            const Variadic& default_value,
            StringPool& string_pool) {
  Row row;
  row.arg_set_id = asi;
  row.key = key_id;
  row.flat_key = flat_key_id;
  row.value_type = string_pool.InternString(
      base::StringView(Variadic::kTypeNames[default_value.type]));
  switch (default_value.type) {
    case Variadic::Type::kInt:
      row.int_value = default_value.int_value;
      break;
    case Variadic::Type::kUint:
      row.int_value = default_value.uint_value;
      break;
    case Variadic::Type::kString:
      row.string_value = default_value.string_value;
      break;
    case Variadic::Type::kReal:
      row.real_value = default_value.real_value;
      break;
    case Variadic::Type::kBool:
      row.int_value = default_value.bool_value;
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
                          std::unordered_map<Id, ArgInfo> arg_info,
                          StringPool& string_pool) {
  std::vector<Row> rows;
  const auto& asi_col_idx = arg_table.ColumnIdxFromName("arg_set_id");
  const auto& key_col_idx = arg_table.ColumnIdxFromName("key");
  if (!asi_col_idx.has_value() || !key_col_idx.has_value()) {
    return rows;
  }
  Query q;
  const Order& o = {key_col_idx.value()};
  q.orders = {o};
  for (const auto& asi : arg_set_ids) {
    const Constraint& c = {asi_col_idx.value(), FilterOp::kEq,
                           SqlValue::Long(asi)};
    q.constraints = {c};

    const auto& defaults = GetArgsForArgSet(arg_info, arg_table, q,
                                            key_col_idx.value(), string_pool);

    for (const auto& [flat_key_id, arg] : defaults) {
      if (arg.show_default) {
        for (const auto& key_id :
             MakeKeys(flat_key_id, defaults, string_pool)) {
          rows.emplace_back(MakeRow(static_cast<uint32_t>(asi), key_id,
                                    flat_key_id, arg.default_value,
                                    string_pool));
        }
      }
    }
  }
  return rows;
}
}  // namespace

DefaultArgs::DefaultArgs(StringPool* string_pool, PerfettoSqlEngine* engine)
    : string_pool_(string_pool), engine_(engine) {}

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

  DescriptorPool descriptor_pool;
  descriptor_pool.AddFromFileDescriptorSet(kWinscopeDescriptor.data(),
                                           kWinscopeDescriptor.size());

  const auto& arg_set_ids = GetArgSetIds(*static_table);
  std::vector<Id> empty_arr;
  auto arg_info =
      GetArgInfoForProto(descriptor_pool, *string_pool_, proto_name,
                         string_pool_->InternString(base::StringView("")),
                         GetAllowedFields(table_name), empty_arr);

  auto table = std::make_unique<tables::DefaultArgTable>(string_pool_);
  for (const auto& row :
       MakeRows(*arg_table, arg_set_ids, arg_info, *string_pool_)) {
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
