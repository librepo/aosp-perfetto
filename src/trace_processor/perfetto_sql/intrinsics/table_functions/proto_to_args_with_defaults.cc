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
#include "perfetto/ext/base/base64.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/protozero/field.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_engine.h"
#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/tables_py.h"
#include "src/trace_processor/tables/android_tables_py.h"
#include "src/trace_processor/tables/winscope_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/descriptors.h"
#include "src/trace_processor/util/proto_to_args_parser.h"

namespace perfetto::trace_processor {
namespace tables {
ArgsWithDefaultsTable::~ArgsWithDefaultsTable() = default;
}  // namespace tables

namespace {
using Row = tables::ArgsWithDefaultsTable::Row;

class Delegate : public util::ProtoToArgsParser::Delegate {
 public:
  using Key = util::ProtoToArgsParser::Key;
  explicit Delegate(StringPool* pool,
                    const uint32_t arg_set_id,
                    std::vector<Row>& rows)
      : pool_(pool), arg_set_id_(arg_set_id), rows_(rows) {}
  ~Delegate() override = default;

  void AddInteger(const Key& key, int64_t res) override {
    Row& r = AddAndReturnNewRow(key);
    r.int_value = res;
  }
  void AddUnsignedInteger(const Key& key, uint64_t res) override {
    Row& r = AddAndReturnNewRow(key);
    r.int_value = res;
  }
  void AddString(const Key& key, const protozero::ConstChars& res) override {
    Row& r = AddAndReturnNewRow(key);
    r.string_value = pool_->InternString(base::StringView((res.ToStdString())));
  }
  void AddString(const Key& key, const std::string& res) override {
    Row& r = AddAndReturnNewRow(key);
    r.string_value = pool_->InternString(base::StringView(res));
  }
  void AddDouble(const Key& key, double res) override {
    Row& r = AddAndReturnNewRow(key);
    r.real_value = res;
  }
  void AddBoolean(const Key& key, bool res) override {
    Row& r = AddAndReturnNewRow(key);
    r.int_value = res;
  }
  void AddBytes(const Key& key, const protozero::ConstBytes& res) override {
    Row& r = AddAndReturnNewRow(key);
    r.string_value = pool_->InternString(base::StringView((res.ToStdString())));
  }
  void AddNull(const Key& key) override { AddAndReturnNewRow(key); }
  void AddPointer(const Key&, const void*) override {
    PERFETTO_FATAL("Unsupported");
  }
  bool AddJson(const Key&, const protozero::ConstChars&) override {
    PERFETTO_FATAL("Unsupported");
  }
  size_t GetArrayEntryIndex(const std::string&) override {
    PERFETTO_FATAL("Unsupported");
  }
  size_t IncrementArrayEntryIndex(const std::string&) override {
    PERFETTO_FATAL("Unsupported");
  }
  PacketSequenceStateGeneration* seq_state() override { return nullptr; }

 private:
  InternedMessageView* GetInternedMessageView(uint32_t, uint64_t) override {
    return nullptr;
  }

  Row& AddAndReturnNewRow(const Key& key) {
    rows_.emplace_back();
    Row& row = rows_.back();
    row.key = pool_->InternString(base::StringView(key.key));
    row.flat_key = pool_->InternString(base::StringView(key.flat_key));
    row.arg_set_id = arg_set_id_;
    return row;
  }

  StringPool* pool_;
  const uint32_t arg_set_id_;
  std::vector<Row>& rows_;
};

base::StatusOr<std::string> GetProtoName(const std::string& table_name) {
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
  if (proto_name.size() == 0) {
    return base::ErrStatus("%s table does not have proto descriptor.",
                           table_name.c_str());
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

base::StatusOr<std::vector<Row>> MakeRows(
    const Table& static_table,
    const std::string& proto_name,
    const std::vector<uint32_t>* allowed_fields,
    DescriptorPool& descriptor_pool,
    StringPool* string_pool) {
  std::vector<Row> rows;
  util::ProtoToArgsParser args_parser{descriptor_pool};
  const auto arg_set_id_col_idx =
      static_table.ColumnIdxFromName("arg_set_id").value();
  const auto base_64_proto_col_idx =
      static_table.ColumnIdxFromName("base64_proto").value();

  std::unordered_set<uint32_t> inflated_arg_sets;
  for (auto it = static_table.IterateRows(); it; ++it) {
    const auto arg_set_id =
        static_cast<uint32_t>(it.Get(arg_set_id_col_idx).AsLong());
    if (inflated_arg_sets.count(arg_set_id) > 0) {
      continue;
    }
    inflated_arg_sets.insert(arg_set_id);
    const auto* raw_proto = it.Get(base_64_proto_col_idx).AsString();
    const auto blob = *base::Base64Decode(raw_proto);
    const auto cb = protozero::ConstBytes{
        reinterpret_cast<const uint8_t*>(blob.data()), blob.size()};
    Delegate delegate(string_pool, arg_set_id, rows);
    const auto status = args_parser.ParseMessage(cb, proto_name, allowed_fields,
                                                 delegate, nullptr, true);
    if (!status.ok()) {
      return status;
    }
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

  auto status_or_proto_name = GetProtoName(table_name);
  if (!status_or_proto_name.ok()) {
    return status_or_proto_name.status();
  }

  auto table = std::make_unique<tables::ArgsWithDefaultsTable>(string_pool_);
  auto allowed_fields = GetAllowedFields(table_name);
  auto status_or_rows =
      MakeRows(*static_table, *status_or_proto_name,
               allowed_fields ? &allowed_fields.value() : nullptr,
               *context_->descriptor_pool_, string_pool_);
  if (!status_or_rows.ok()) {
    return status_or_rows.status();
  }

  for (const auto& row : *status_or_rows) {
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
