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

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/protozero/field.h"
#include "perfetto/protozero/message.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/trace_processor/basic_types.h"
#include "protos/perfetto/common/descriptor.pbzero.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/column/types.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_engine.h"
#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/tables_py.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/android_tables_py.h"
#include "src/trace_processor/tables/winscope_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/types/variadic.h"
#include "src/trace_processor/util/descriptors.h"
#include "src/trace_processor/util/proto_to_args_parser.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::trace_processor {
namespace tables {
DefaultArgTable::~DefaultArgTable() = default;
}  // namespace tables

namespace {
using Row = tables::DefaultArgTable::Row;
using Id = StringPool::Id;

class Delegate : public util::ProtoToArgsParser::Delegate {
 public:
  using Key = util::ProtoToArgsParser::Key;
  explicit Delegate(StringPool* pool) : pool_(pool) {}
  ~Delegate() override = default;

  void AddInteger(const Key& key, int64_t res) override {
    rows_.emplace_back();
    Row& r = rows_.back();
    r.key = pool_->InternString(base::StringView(key.key));
    r.flat_key = pool_->InternString(base::StringView(key.flat_key));
    r.int_value = res;
  }
  void AddUnsignedInteger(const Key&, uint64_t) override {
    PERFETTO_FATAL("TODO add support");
  }
  void AddString(const Key&, const protozero::ConstChars&) override {
    PERFETTO_FATAL("TODO add support");
  }
  void AddString(const Key& key, const std::string& str) override {
    rows_.emplace_back();
    Row& r = rows_.back();
    r.key = pool_->InternString(base::StringView(key.key));
    r.flat_key = pool_->InternString(base::StringView(key.flat_key));
    r.string_value = pool_->InternString(base::StringView(str));
  }
  void AddDouble(const Key&, double) override {
    PERFETTO_FATAL("TODO add support");
  }
  void AddPointer(const Key&, const void*) override {
    PERFETTO_FATAL("Unsupported");
  }
  void AddBoolean(const Key&, bool) override {
    PERFETTO_FATAL("TODO add support");
  }
  void AddBytes(const Key&, const protozero::ConstBytes&) override {
    PERFETTO_FATAL("TODO add support");
  }
  bool AddJson(const Key&, const protozero::ConstChars&) override {
    PERFETTO_FATAL("Unsupported");
  }
  void AddNull(const Key&) override { PERFETTO_FATAL("Unsupported"); }
  size_t GetArrayEntryIndex(const std::string&) override {
    PERFETTO_FATAL("Unsupported");
  }
  size_t IncrementArrayEntryIndex(const std::string&) override {
    PERFETTO_FATAL("Unsupported");
  }
  PacketSequenceStateGeneration* seq_state() override { return nullptr; }

  const std::vector<Row>& rows() const { return rows_; }

 private:
  InternedMessageView* GetInternedMessageView(uint32_t, uint64_t) override {
    return nullptr;
  }

  StringPool* pool_;
  std::vector<Row> rows_;
};

// TODO: pass this in from caller instead of hardcoding this here.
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

base::Status WriteDefaultField(const FieldDescriptor& field,
                               protozero::Message* message) {
  using protos::pbzero::FieldDescriptorProto;
  switch (field.type()) {
    case FieldDescriptorProto::TYPE_INT64: {
      // TODO: add proper error handling to conversion.
      int64_t value = base::StringToInt64(field.default_value()).value();
      message->AppendVarInt(field.number(), value);
      return base::OkStatus();
    }
    case FieldDescriptorProto::TYPE_FLOAT:
    case FieldDescriptorProto::TYPE_DOUBLE: {
      double value = base::StringToDouble(field.default_value()).value();
      message->AppendFixed(field.number(), value);
      return base::OkStatus();
    }
    case FieldDescriptorProto::TYPE_STRING: {
      message->AppendString(field.number(), field.default_value());
      return base::OkStatus();
    }
    default:
      return base::ErrStatus("TODO: add support for type");
  }
  PERFETTO_FATAL("For GCC");
}

base::Status CreateDefaultMessage(const DescriptorPool& pool,
                                  const ProtoDescriptor& descriptor,
                                  protozero::Message* message) {
  for (const auto& [id, field] : descriptor.fields()) {
    // Don't recurse
    if (field.is_repeated()) {
      continue;
    }
    if (field.type() != protos::pbzero::FieldDescriptorProto::TYPE_MESSAGE) {
      if (!field.default_value().empty()) {
        RETURN_IF_ERROR(WriteDefaultField(field, message));
      }
      continue;
    }
    if (!field.default_value().empty()) {
      return base::ErrStatus(
          "Unexpected non-empty default value for message field %s",
          field.name().c_str());
    }
    auto* nested = message->BeginNestedMessage<protozero::Message>(id);
    auto idx = pool.FindDescriptorIdx(field.resolved_type_name());
    if (!idx) {
      return base::ErrStatus(
          "Unable to find type %s to parse field %s (in proto message %s)",
          field.resolved_type_name().c_str(), field.name().c_str(),
          descriptor.full_name().c_str());
    }
    RETURN_IF_ERROR(
        CreateDefaultMessage(pool, pool.descriptors()[*idx], nested));
  }
  return base::OkStatus();
}

}  // namespace

DefaultArgs::DefaultArgs(StringPool* string_pool,
                         PerfettoSqlEngine* engine,
                         TraceProcessorContext* context)
    : string_pool_(string_pool), engine_(engine), context_(context) {}

base::StatusOr<std::unique_ptr<Table>> DefaultArgs::ComputeTable(
    const std::vector<SqlValue>& arguments) {
  PERFETTO_CHECK(arguments.size() == 1);
  if (arguments[0].type != SqlValue::kString) {
    return base::ErrStatus("default_args takes table name as a string.");
  }
  std::string table_name = arguments[0].AsString();

  const Table* in_table = engine_->GetStaticTableOrNull(table_name);
  if (!in_table) {
    return base::ErrStatus("Failed to find %s table.", table_name.c_str());
  }

  std::string proto_name = GetProtoName(table_name);
  if (proto_name.size() == 0) {
    return base::ErrStatus("%s table does not have proto descriptor.",
                           table_name.c_str());
  }

  std::optional<uint32_t> idx =
      context_->descriptor_pool_->FindDescriptorIdx(proto_name);
  if (!idx) {
    return base::ErrStatus("Failed to find proto descriptor for %s",
                           proto_name.c_str());
  }

  const auto& descriptor = context_->descriptor_pool_->descriptors()[*idx];
  protozero::HeapBuffered<protozero::Message> message;
  RETURN_IF_ERROR(CreateDefaultMessage(*context_->descriptor_pool_, descriptor,
                                       message.get()));
  util::ProtoToArgsParser parser(*context_->descriptor_pool_);
  std::vector<uint8_t> ser = message.SerializeAsArray();

  // TODO: plumb proper allowed_fields here.
  Delegate del(context_->storage->mutable_string_pool());
  RETURN_IF_ERROR(
      parser.ParseMessage({ser.data(), ser.size()}, proto_name, {}, del));

  std::vector<uint32_t> arg_set_ids;
  uint32_t arg_set_id_col = in_table->ColumnIdxFromName("arg_set_id").value();
  for (auto it = in_table->IterateRows(); it; ++it) {
    arg_set_ids.push_back(
        static_cast<uint32_t>(it.Get(arg_set_id_col).AsLong()));
  }
  std::sort(arg_set_ids.begin(), arg_set_ids.end());
  arg_set_ids.erase(std::unique(arg_set_ids.begin(), arg_set_ids.end()),
                    arg_set_ids.end());

  const auto& args = context_->storage->arg_table();
  auto table = std::make_unique<tables::DefaultArgTable>(string_pool_);
  std::unordered_set<StringId> seen;
  for (uint32_t id : arg_set_ids) {
    seen.clear();

    Query q;
    q.constraints.push_back({args.arg_set_id().eq(id)});
    for (auto it = args.FilterToIterator(q); it; ++it) {
      seen.emplace(it.key());
    }

    for (const auto& row : del.rows()) {
      if (seen.find(row.key) != seen.end()) {
        continue;
      }
      table->Insert(row);
    }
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
