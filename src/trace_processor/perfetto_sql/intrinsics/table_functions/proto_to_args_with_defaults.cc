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

#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/proto_to_args_with_defaults.h"
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/protozero/proto_utils.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/table.h"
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
ArgsWithDefaultsTable::~ArgsWithDefaultsTable() = default;
}  // namespace tables

namespace {
using Row = tables::ArgsWithDefaultsTable::Row;
using Id = StringPool::Id;

struct ArgRow {
  uint32_t arg_set_id;
  std::string_view key;
  std::string_view flat_key;
};

class FakeProto {
 public:
  uint32_t full_key_end_pos_;
  uint32_t flat_key_end_pos_;

  class Iterator {
   public:
    Iterator(const FakeProto& proto, uint32_t group_begin)
        : proto_{&proto},
          group_begin_{group_begin},
          group_end_{FindNextRowNotInGroup(proto, group_begin)} {}

    FakeProto operator*() const {
      return FakeProto(*proto_->rows_, group_begin_, group_end_,
                       proto_->full_key_end_pos_, proto_->flat_key_end_pos_);
    }

    Iterator& operator++() {
      group_begin_ = group_end_;
      group_end_ = FindNextRowNotInGroup(*proto_, group_begin_);
      return *this;
    }

    explicit operator bool() const {
      return group_begin_ < proto_->row_end_ && group_begin_ < group_end_;
    }

   private:
    std::optional<std::string_view> ExtractGroupFromRow(
        const FakeProto& proto,
        const uint32_t group_prefix_start,
        const uint32_t row_index) const {
      if (row_index == proto.row_end_) {
        return std::nullopt;
      }
      const auto& rows = *proto.rows_;
      const auto& full_key = rows[row_index].key;
      if (full_key.size() - 1 < group_prefix_start) {
        return std::nullopt;
      }
      std::string_view field_key = full_key.substr(group_prefix_start);
      return field_key.substr(0, field_key.find_first_of("."));
    }

    uint32_t FindNextRowNotInGroup(const FakeProto& proto,
                                   uint32_t group_end) const {
      const auto group_prefix_start =
          proto.GetPrefixStart(proto.full_key_end_pos_);
      const auto expected_group =
          ExtractGroupFromRow(proto, group_prefix_start, group_end);
      std::optional<std::string_view> group = expected_group;
      while (expected_group.has_value() && group == expected_group &&
             group_end < proto.row_end_) {
        group_end++;
        group = ExtractGroupFromRow(proto, group_prefix_start, group_end);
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
            uint32_t full_key_end_pos,
            uint32_t flat_key_end_pos)
      : full_key_end_pos_{full_key_end_pos},
        flat_key_end_pos_{flat_key_end_pos},
        rows_{&sorted_rows},
        row_begin_{row_begin},
        row_end_{row_end} {}

  Iterator IterateFields() const { return Iterator{*this, row_begin_}; }

  std::string_view Name() const {
    std::string_view full_key = rows_->at(row_begin_).key;
    auto field_start = GetPrefixStart(full_key_end_pos_);
    std::string_view field_key = full_key.substr(field_start);
    std::string_view field_name_with_possible_index =
        field_key.substr(0, field_key.find_first_of("."));
    return field_name_with_possible_index.substr(
        0, field_name_with_possible_index.find_first_of("["));
  }

  std::string_view FullGrouping() const {
    std::string_view full_key = rows_->at(row_begin_).key;
    return ExtractGrouping(full_key, full_key_end_pos_);
  }

  std::string_view FlatGrouping() const {
    std::string_view flat_key = rows_->at(row_begin_).flat_key;
    return ExtractGrouping(flat_key, flat_key_end_pos_);
  }

  std::string_view KeyPrefix() const {
    std::string_view full_key = rows_->at(row_begin_).key;
    return full_key.substr(0, full_key_end_pos_);
  }

  std::string_view FlatKeyPrefix() const {
    std::string_view flat_key = rows_->at(row_begin_).flat_key;
    return flat_key.substr(0, flat_key_end_pos_);
  }

 private:
  const std::vector<ArgRow>* rows_;
  const uint32_t row_begin_;
  const uint32_t row_end_;

  uint32_t GetPrefixStart(const uint32_t key_end_pos) const {
    return key_end_pos == 0 ? 0 : key_end_pos + 1;
  }

  std::string_view ExtractGrouping(const std::string_view& key,
                                   const uint32_t key_end_pos) const {
    auto field_start = GetPrefixStart(key_end_pos);
    auto field_end = key.substr(field_start).find_first_of(".");
    if (field_end == std::string::npos) {
      return key;
    }
    return key.substr(0, field_start + field_end);
  }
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
  fprintf(stderr, "%s %s\n", field.name().c_str(),
          field.default_value().c_str());
  auto default_value = field.default_value();
  switch (field.type()) {
    case FieldDescriptorProto::TYPE_INT32:
    case FieldDescriptorProto::TYPE_SFIXED32:
    case FieldDescriptorProto::TYPE_ENUM:
      return Variadic::Integer(
          base::StringToInt32(default_value.size() > 0 ? default_value : "0")
              .value());
    case FieldDescriptorProto::TYPE_SINT32:
      return Variadic::Integer(protozero::proto_utils::ZigZagDecode(
          base::StringToInt64(default_value.size() > 0 ? default_value : "0")
              .value()));
    case FieldDescriptorProto::TYPE_INT64:
    case FieldDescriptorProto::TYPE_SFIXED64:
      return Variadic::Integer(
          base::StringToInt64(default_value.size() > 0 ? default_value : "0")
              .value());
    case FieldDescriptorProto::TYPE_SINT64:
      return Variadic::Integer(protozero::proto_utils::ZigZagDecode(
          base::StringToInt64(default_value.size() > 0 ? default_value : "0")
              .value()));
    case FieldDescriptorProto::TYPE_UINT32:
    case FieldDescriptorProto::TYPE_FIXED32:
      return Variadic::UnsignedInteger(
          base::StringToUInt32(default_value.size() > 0 ? default_value : "0")
              .value());
    case FieldDescriptorProto::TYPE_UINT64:
    case FieldDescriptorProto::TYPE_FIXED64:
      return Variadic::UnsignedInteger(
          base::StringToUInt64(default_value.size() > 0 ? default_value : "0")
              .value());
    case FieldDescriptorProto::TYPE_BOOL:
      return Variadic::Boolean(default_value == "true");
    case FieldDescriptorProto::TYPE_FLOAT:
    case FieldDescriptorProto::TYPE_DOUBLE:
      return Variadic::Real(
          base::StringToDouble(default_value.size() > 0 ? default_value : "0")
              .value());
    case FieldDescriptorProto::TYPE_BYTES:
      return Variadic::String(string_pool.InternString(base::StringView("")));
    case FieldDescriptorProto::TYPE_STRING:
      return Variadic::String(
          string_pool.InternString(base::StringView(default_value)));
    default:
      return Variadic::Null();
  }
}

Row MakeRow(const uint32_t asi,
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

std::string MakeKeyFromPrefix(const std::string& key_prefix,
                              const std::string& field_name) {
  return (key_prefix.empty() ? "" : key_prefix + ".") + field_name;
}

void IterateDefaults(
    std::vector<Row>& rows,
    const uint32_t asi,
    const ProtoDescriptor& proto_descriptor,
    const std::unordered_set<std::string_view>& existing_fields,
    const std::string_view& full_key_prefix,
    const std::string_view& flat_key_prefix,
    const std::optional<std::vector<uint32_t>>& allowed_fields,
    StringPool& string_pool) {
  for (const auto& [id, field_descriptor] : proto_descriptor.fields()) {
    bool is_allowed =
        field_descriptor.is_extension() || !allowed_fields.has_value() ||
        std::find(allowed_fields.value().begin(), allowed_fields.value().end(),
                  field_descriptor.number()) != allowed_fields.value().end();
    if (!is_allowed) {
      continue;
    }
    const std::string& field_name = field_descriptor.name();
    bool field_exists =
        existing_fields.find(field_name) != existing_fields.cend();
    if (field_exists) {
      continue;
    }
    rows.emplace_back(MakeRow(
        asi,
        string_pool.InternString(base::StringView(
            MakeKeyFromPrefix(std::string(full_key_prefix), field_name))),
        string_pool.InternString(base::StringView(
            MakeKeyFromPrefix(std::string(flat_key_prefix), field_name))),
        GetDefaultValue(field_descriptor, string_pool), string_pool));
  }
}

void AddDefaultRows(std::vector<Row>& rows,
                    const uint32_t asi,
                    const FakeProto& message,
                    const std::string& proto_name,
                    const std::optional<std::vector<uint32_t>> allowed_fields,
                    const DescriptorPool& descriptor_pool,
                    StringPool& string_pool) {
  auto existing_fields = std::unordered_set<std::string_view>{};

  const std::optional<uint32_t> idx =
      descriptor_pool.FindDescriptorIdx(proto_name);
  if (!idx) {
    fprintf(stderr, "Failed to find proto descriptor for %s \n",
            proto_name.c_str());
    return;
  }
  const auto& proto_descriptor = descriptor_pool.descriptors()[*idx];
  for (auto it = message.IterateFields(); it; ++it) {
    auto field = *it;
    const auto name = field.Name();
    existing_fields.insert(name);
    const auto* field_descriptor =
        proto_descriptor.FindFieldByName(std::string(name));
    if (field_descriptor &&
        field_descriptor->type() ==
            protos::pbzero::FieldDescriptorProto::TYPE_MESSAGE) {
      field.full_key_end_pos_ =
          static_cast<uint32_t>(field.FullGrouping().size());
      field.flat_key_end_pos_ =
          static_cast<uint32_t>(field.FlatGrouping().size());
      AddDefaultRows(rows, asi, field, field_descriptor->resolved_type_name(),
                     std::nullopt, descriptor_pool, string_pool);
    }
  }

  IterateDefaults(rows, asi, proto_descriptor, existing_fields,
                  message.KeyPrefix(), message.FlatKeyPrefix(), allowed_fields,
                  string_pool);
}

std::vector<Row> MakeRows(
    const Table& arg_table,
    const std::unordered_set<uint32_t>& arg_set_ids,
    const std::string& proto_name,
    const std::optional<std::vector<uint32_t>>& allowed_fields,
    DescriptorPool& descriptor_pool,
    StringPool& string_pool) {
  std::vector<Row> rows;
  const auto asi_col_idx = arg_table.ColumnIdxFromName("arg_set_id").value();
  const auto full_key_col_idx = arg_table.ColumnIdxFromName("key").value();
  const auto flat_key_col_idx = arg_table.ColumnIdxFromName("flat_key").value();

  Query q;
  const Order& o = {full_key_col_idx};
  q.orders = {o};
  for (const auto asi : arg_set_ids) {
    const Constraint& c = {asi_col_idx, FilterOp::kEq, SqlValue::Long(asi)};
    q.constraints = {c};

    std::vector<ArgRow> sorted_arg_rows = {};
    for (auto it = arg_table.QueryToIterator(q); it; ++it) {
      ArgRow arg_row;
      arg_row.arg_set_id = asi;
      arg_row.key = it.Get(full_key_col_idx).AsString();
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

ProtoToArgsWithDefaults::ProtoToArgsWithDefaults(StringPool* string_pool,
                                                 PerfettoSqlEngine* engine,
                                                 TraceProcessorContext* context)
    : string_pool_(string_pool), engine_(engine), context_(context) {}

base::StatusOr<std::unique_ptr<Table>> ProtoToArgsWithDefaults::ComputeTable(
    const std::vector<SqlValue>& arguments) {
  PERFETTO_CHECK(arguments.size() == 1);
  if (arguments[0].type != SqlValue::kString) {
    return base::ErrStatus(
        "proto_to_args_with_defaults takes table name as a string.");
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

  const auto arg_set_ids = GetArgSetIds(*static_table);

  auto table = std::make_unique<tables::ArgsWithDefaultsTable>(string_pool_);
  for (const auto& row : MakeRows(*arg_table, arg_set_ids, proto_name,
                                  GetAllowedFields(table_name),
                                  *context_->descriptor_pool_, *string_pool_)) {
    table->Insert(row);
  }
  return std::unique_ptr<Table>(std::move(table));
}

Table::Schema ProtoToArgsWithDefaults::CreateSchema() {
  return tables::ArgsWithDefaultsTable::ComputeStaticSchema();
}

std::string ProtoToArgsWithDefaults::TableName() {
  return tables::ArgsWithDefaultsTable::Name();
}

uint32_t ProtoToArgsWithDefaults::EstimateRowCount() {
  // 50 defaults per 100 elements per 100 entries
  return 500000;
}
}  // namespace perfetto::trace_processor
