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
#include <any>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_view.h"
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
  std::unordered_set<int32_t> repeated_field_indices;
  std::vector<std::unordered_map<Id, int32_t>>
      non_default_repeated_parent_indices;
  std::vector<std::unordered_map<Id, int32_t>> default_repeated_parent_indices;
  bool show_default = true;
  std::vector<Id> keys;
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

std::unordered_set<uint32_t> GetArgSetIds(const Table& static_table) {
  std::unordered_set<uint32_t> arg_set_ids;
  const auto& col_idx = static_table.ColumnIdxFromName("arg_set_id");
  for (auto it = static_table.IterateRows(); it; ++it) {
    const auto& asi = static_cast<uint32_t>(it.Get(col_idx.value()).AsLong());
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

struct ArgRow {
  uint32_t arg_set_id;
  std::string key;
  std::string flat_key;
};

class FakeProto {
 public:
  using FullKey = std::string;
  uint32_t key_end_pos_;
  uint32_t flat_key_end_pos_;

  class Iterator {
   public:
    Iterator(const FakeProto& proto, uint32_t group_begin)
        : proto_{&proto},
          group_begin_{group_begin},
          group_end_{FindGroupEnd(proto, group_begin)} {}

    FakeProto operator*() const {
      return FakeProto(*proto_->rows_, group_begin_, group_end_,
                       proto_->key_end_pos_, proto_->flat_key_end_pos_);
    }

    Iterator& operator++() {
      group_begin_ = group_end_;
      group_end_ = FindGroupEnd(*proto_, group_begin_);
      return *this;
    }

    explicit operator bool() const {
      return group_begin_ != proto_->row_end_ && group_begin_ < group_end_;
    }

   private:
    uint32_t FindGroupEnd(const FakeProto& proto, uint32_t group_begin) const {
      uint32_t group_end = group_begin;
      const auto& rows = *proto.rows_;
      auto& full_key = rows[group_end].key;
      if (full_key.size() < proto.key_end_pos_ + 1) {
        return group_end;
      }
      std::string key_minus_group_prefix =
          proto.key_end_pos_ == 0 ? full_key
                                  : full_key.substr(proto.key_end_pos_ + 1);

      const auto& expected_group = key_minus_group_prefix.substr(
          0, key_minus_group_prefix.find_first_of("."));

      std::string group = expected_group;
      while (group == expected_group && group_end < proto.row_end_) {
        group_end++;
        auto& row_key = rows[group_end].key;
        if (row_key.size() < proto.key_end_pos_ + 1) {
          break;
        }
        key_minus_group_prefix = proto.key_end_pos_ == 0
                                     ? row_key
                                     : row_key.substr(proto.key_end_pos_ + 1);
        group = key_minus_group_prefix.substr(
            0, key_minus_group_prefix.find_first_of("."));
      }
      return group_end;
    }

    const FakeProto* proto_;
    uint32_t group_begin_;
    uint32_t group_end_;
  };

  FakeProto(const std::vector<ArgRow>& sorted_rows,
            uint32_t row_begin,
            uint32_t row_end,
            uint32_t key_end_pos,
            uint32_t flat_key_end_pos)
      : key_end_pos_{key_end_pos},
        flat_key_end_pos_{flat_key_end_pos},
        rows_{&sorted_rows},
        row_begin_{row_begin},
        row_end_{row_end} {}

  Iterator IterateFields() const { return Iterator{*this, row_begin_}; }

  std::string Name() const {
    std::string full_key = rows_->at(row_begin_).key;
    if (full_key.size() < key_end_pos_ + 1) {
      return "";
    }
    std::string key_minus_group_prefix =
        key_end_pos_ == 0 ? full_key : full_key.substr(key_end_pos_ + 1);
    std::string key_with_possible_index = key_minus_group_prefix.substr(
        0, key_minus_group_prefix.find_first_of("."));
    return key_with_possible_index.substr(
        0, key_with_possible_index.find_first_of("["));
  }

  std::string FullGrouping() const {
    std::string full_key = rows_->at(row_begin_).key;
    auto start = key_end_pos_ == 0 ? 0 : (key_end_pos_ + 1);
    auto field_key_end = full_key.substr(start).find_first_of(".");
    if (field_key_end == std::string::npos) {
      return full_key;
    }
    return full_key.substr(0, start + field_key_end);
  }

  std::string FlatGrouping() const {
    std::string flat_key = rows_->at(row_begin_).flat_key;
    auto start = flat_key_end_pos_ == 0 ? 0 : (flat_key_end_pos_ + 1);
    auto field_key_end = flat_key.substr(start).find_first_of(".");
    if (field_key_end == std::string::npos) {
      return flat_key;
    }
    return flat_key.substr(0, start + field_key_end);
  }

  std::string KeyPrefix() const {
    std::string full_key = rows_->at(row_begin_).key;
    return full_key.substr(0, key_end_pos_);
  }

  std::string FlatKeyPrefix() const {
    std::string flat_key = rows_->at(row_begin_).flat_key;
    return flat_key.substr(0, flat_key_end_pos_);
  }

 private:
  const std::vector<ArgRow>* rows_;
  const uint32_t row_begin_;
  const uint32_t row_end_;
};

void IterateDefaults(std::vector<Row>& rows,
                     const uint32_t& asi,
                     const ProtoDescriptor& proto_descriptor,
                     const std::unordered_set<std::string>& existing_fields,
                     const std::string& key_prefix,
                     const std::string& flat_key_prefix,
                     const std::optional<std::vector<uint32_t>>& allowed_fields,
                     const DescriptorPool& descriptor_pool,
                     StringPool& string_pool

) {
  for (const auto& [id, field_descriptor] : proto_descriptor.fields()) {
    bool is_allowed =
        field_descriptor.is_extension() || !allowed_fields.has_value() ||
        std::find(allowed_fields.value().begin(), allowed_fields.value().end(),
                  field_descriptor.number()) != allowed_fields.value().end();
    if (!is_allowed) {
      continue;
    }
    std::string field_name = field_descriptor.name();
    bool field_exists =
        existing_fields.find(field_name) != existing_fields.cend();
    if (field_exists) {
      continue;
    }
    std::string key = (key_prefix.empty() ? "" : key_prefix + ".") + field_name;
    std::string flat_key =
        (flat_key_prefix.empty() ? "" : flat_key_prefix + ".") + field_name;
    rows.emplace_back(
        MakeRow(asi, string_pool.InternString(base::StringView(key)),
                string_pool.InternString(base::StringView(flat_key)),
                GetDefaultValue(field_descriptor, string_pool), string_pool));

    if (field_descriptor.type() ==
            protos::pbzero::FieldDescriptorProto::TYPE_MESSAGE &&
        !field_descriptor.is_repeated()) {
      const std::optional<uint32_t>& idx = descriptor_pool.FindDescriptorIdx(
          field_descriptor.resolved_type_name());
      if (!idx) {
        fprintf(stderr, "Failed to find proto descriptor for %s \n",
                field_descriptor.resolved_type_name().c_str());
        return;
      }
      const auto& inner_descriptor = descriptor_pool.descriptors()[*idx];
      IterateDefaults(rows, asi, inner_descriptor, {}, key, flat_key, {},
                      descriptor_pool, string_pool);
    }
  }
}

void AddDefaultRows(std::vector<Row>& rows,
                    const uint32_t& asi,
                    const FakeProto& message,
                    const std::string& proto_name,
                    const std::optional<std::vector<uint32_t>> allowed_fields,
                    const DescriptorPool& descriptor_pool,
                    StringPool& string_pool) {
  auto existing_fields = std::unordered_set<std::string>{};

  fprintf(stderr, "proto %s \n", proto_name.c_str());
  const std::optional<uint32_t>& idx =
      descriptor_pool.FindDescriptorIdx(proto_name);
  if (!idx) {
    fprintf(stderr, "Failed to find proto descriptor for %s \n",
            proto_name.c_str());
    return;
  }
  const auto& proto_descriptor = descriptor_pool.descriptors()[*idx];
  for (auto it = message.IterateFields(); it; ++it) {
    auto field = *it;
    fprintf(stderr, "new field %s \n", field.KeyPrefix().c_str());
    const auto& name = field.Name();
    existing_fields.insert(name);
    fprintf(stderr, "inserting name %s \n", name.c_str());
    const auto* field_descriptor = proto_descriptor.FindFieldByName(name);
    if (field_descriptor &&
        field_descriptor->type() ==
            protos::pbzero::FieldDescriptorProto::TYPE_MESSAGE) {
      auto grouping = field.FullGrouping();
      fprintf(stderr, "grouping %s \n", grouping.c_str());
      field.key_end_pos_ = static_cast<uint32_t>(grouping.size());
      field.flat_key_end_pos_ =
          static_cast<uint32_t>(field.FlatGrouping().size());
      AddDefaultRows(rows, asi, field, field_descriptor->resolved_type_name(),
                     std::nullopt, descriptor_pool, string_pool);
    }
  }

  IterateDefaults(rows, asi, proto_descriptor, existing_fields,
                  message.KeyPrefix(), message.FlatKeyPrefix(), allowed_fields,
                  descriptor_pool, string_pool);
  fprintf(stderr, "done with %s \n", proto_name.c_str());
}

std::vector<Row> MakeRows(
    const Table& arg_table,
    std::unordered_set<uint32_t> arg_set_ids,
    const std::string& proto_name,
    const std::optional<std::vector<uint32_t>>& allowed_fields,
    DescriptorPool& descriptor_pool,
    StringPool& string_pool) {
  std::vector<Row> rows;
  const auto asi_col_idx = arg_table.ColumnIdxFromName("arg_set_id").value();
  const auto key_col_idx = arg_table.ColumnIdxFromName("key").value();
  const auto flat_key_col_idx = arg_table.ColumnIdxFromName("flat_key").value();

  Query q;
  const Order& o = {key_col_idx};
  q.orders = {o};
  for (const auto& asi : arg_set_ids) {
    const Constraint& c = {asi_col_idx, FilterOp::kEq, SqlValue::Long(asi)};
    q.constraints = {c};

    std::vector<ArgRow> sorted_arg_rows = {};
    for (auto it = arg_table.QueryToIterator(q); it; ++it) {
      ArgRow arg_row;
      arg_row.arg_set_id = asi;
      arg_row.key = it.Get(key_col_idx).AsString();
      arg_row.flat_key = it.Get(flat_key_col_idx).AsString();
      sorted_arg_rows.emplace_back(arg_row);
    }
    FakeProto root_message(sorted_arg_rows, 0,
                           static_cast<uint32_t>(sorted_arg_rows.size()), 0, 0);
    AddDefaultRows(rows, asi, root_message, proto_name, allowed_fields,
                   descriptor_pool, string_pool);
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

  auto table = std::make_unique<tables::DefaultArgTable>(string_pool_);
  for (const auto& row :
       MakeRows(*arg_table, arg_set_ids, proto_name,
                GetAllowedFields(table_name), descriptor_pool, *string_pool_)) {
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
