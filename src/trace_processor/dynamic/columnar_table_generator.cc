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

#include "src/trace_processor/dynamic/columnar_table_generator.h"

#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/sqlite/sqlite_registration_tracker.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"
#include "src/trace_processor/util/sql_argument.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace {

std::string RemoveDelimiters(base::StringView arg) {
  if (arg.size() < 3) {
    return "";
  }
  if (arg.at(0) != '\'' || arg.at(arg.size() - 1) != '\'') {
    return "";
  }
  return arg.substr(1, arg.size() - 2).ToStdString();
}

base::Optional<ColumnType> ConvertArgTypeToColumnType(sql_argument::Type type) {
  using Type = sql_argument::Type;
  switch (type) {
    case Type::kBool:
    case Type::kUint:
      return ColumnType::kUint32;
    case Type::kInt:
      return ColumnType::kInt32;
    case Type::kLong:
      return ColumnType::kInt64;
    case Type::kDouble:
    case Type::kFloat:
      return ColumnType::kDouble;
    case Type::kString:
      return ColumnType::kString;
    case Type::kId:
      return ColumnType::kId;
    case Type::kProto:
    case Type::kBytes:
      return base::nullopt;
  }
  PERFETTO_FATAL("For GCC");
}

class GeneratorBuilder {
 public:
  explicit GeneratorBuilder(std::string table_name, StringPool* pool)
      : table_name_(std::move(table_name)), string_pool_(pool) {}

  base::Status Init(std::vector<sql_argument::ArgumentDefinition> defs) {
    for (const auto& def : defs) {
      auto opt_col_type = ConvertArgTypeToColumnType(def.type());
      if (!opt_col_type) {
        return base::ErrStatus(
            "column %s does not have a valid type: BYTES/PROTO types are not "
            "allowed in EXTEND_TABLE",
            def.name().c_str());
      }
      AddColumn(def.name(), *opt_col_type);
    }
    return base::OkStatus();
  }

  base::Status PopulateFromIterator(Iterator iterator) {
    for (; iterator.Next(); ++row_count_) {
      for (uint32_t i = 0; i < iterator.ColumnCount(); ++i) {
        base::Status status = Append(i, iterator.Get(i));
        if (!status.ok()) {
          return base::ErrStatus("[column=%s]: %s",
                                 iterator.GetColumnName(i).c_str(),
                                 status.c_message());
        }
      }
    }
    return iterator.Status();
  }

  std::unique_ptr<ColumnarTableGenerator> Build() && {
    return std::unique_ptr<ColumnarTableGenerator>(new ColumnarTableGenerator(
        std::move(table_name_),
        std::unique_ptr<Table>(new Table(Table::CreateAdvanced(
            string_pool_, std::move(descriptors_), row_count_))),
        std::move(storage_)));
  }

 private:
  template <typename T>
  void AddColumn(NullTermStringView name, ColumnType type) {
    using TypedCol = TypedColumn<base::Optional<T>>;
    using stored_type = typename TypedCol::stored_type;
    const char* name_ptr =
        string_pool_->Get(string_pool_->InternString(name)).c_str();
    storage_.emplace_back(std::unique_ptr<ColumnStorage<stored_type>>(
        new ColumnStorage<stored_type>()));
    descriptors_.emplace_back(
        Table::ColumnDescriptor{name_ptr, type, TypedCol::default_flags(),
                                RowMap(), storage_.back().get()});
  }

  void AddIdColumn(NullTermStringView name, ColumnType type) {
    const char* name_ptr =
        string_pool_->Get(string_pool_->InternString(name)).c_str();
    storage_.emplace_back(std::unique_ptr<ColumnStorageBase>());
    descriptors_.emplace_back(Table::ColumnDescriptor{
        name_ptr, type, IdColumn<BaseId>::kIdFlags, RowMap(), nullptr});
  }

  void AddColumn(NullTermStringView name, ColumnType type) {
    switch (type) {
      case ColumnType::kDouble:
        return AddColumn<double>(name, type);
      case ColumnType::kInt32:
        return AddColumn<int32_t>(name, type);
      case ColumnType::kUint32:
        return AddColumn<uint32_t>(name, type);
      case ColumnType::kInt64:
        return AddColumn<int64_t>(name, type);
      case ColumnType::kString:
        return AddColumn<StringPool::Id>(name, type);
      case ColumnType::kId:
        return AddIdColumn(name, type);
      case ColumnType::kDummy:
        PERFETTO_FATAL("Invalid column type");
    }
    PERFETTO_FATAL("For GCC");
  }

  template <typename T>
  base::Status Append(uint32_t column_idx, SqlValue value) {
    using stored_type = typename TypedColumn<base::Optional<T>>::stored_type;
    auto* typed =
        static_cast<ColumnStorage<stored_type>*>(storage_[column_idx].get());
    base::Optional<T> res;
    RETURN_IF_ERROR(sqlite_utils::ExtractFromSqlValue(value, res));
    typed->Append(res);
    return base::OkStatus();
  }

  base::Status Append(uint32_t column_idx, SqlValue value) {
    switch (descriptors_[column_idx].type) {
      case ColumnType::kDouble:
        return Append<double>(column_idx, value);
      case ColumnType::kInt32:
        return Append<int32_t>(column_idx, value);
      case ColumnType::kUint32:
        return Append<uint32_t>(column_idx, value);
      case ColumnType::kInt64:
        return Append<int64_t>(column_idx, value);
      case ColumnType::kString: {
        base::Optional<const char*> res;
        RETURN_IF_ERROR(sqlite_utils::ExtractFromSqlValue(value, res));
        auto* typed = static_cast<ColumnStorage<StringPool::Id>*>(
            storage_[column_idx].get());
        typed->Append(string_pool_->InternString(res.value_or(nullptr)));
        return base::OkStatus();
      }
      case ColumnType::kId: {
        base::Optional<uint32_t> res;
        RETURN_IF_ERROR(sqlite_utils::ExtractFromSqlValue(value, res));
        if (!res) {
          return base::ErrStatus("cannot add NULL to id column");
        }
        descriptors_[column_idx].id_storage.Insert(*res);
        return base::OkStatus();
      }
      case ColumnType::kDummy:
        PERFETTO_FATAL("Invalid extension column type");
    }
  }

  std::string table_name_;
  StringPool* string_pool_ = nullptr;
  uint32_t row_count_ = 0;
  std::vector<Table::ColumnDescriptor> descriptors_;
  std::vector<std::unique_ptr<ColumnStorageBase>> storage_;
};

}  // namespace

ColumnarTableGenerator::ColumnarTableGenerator(
    std::string name,
    std::unique_ptr<Table> cached_table,
    std::vector<std::unique_ptr<ColumnStorageBase>> cached_storage)
    : name_(std::move(name)),
      cached_table_(std::move(cached_table)),
      cached_storage_(std::move(cached_storage)) {}

ColumnarTableGenerator::~ColumnarTableGenerator() = default;

base::Status ColumnarTableGenerator::Create(
    TraceProcessor* trace_processor,
    StringPool* pool,
    SqliteRegistrationTracker* registration_tracker,
    int argc,
    const char* const* argv,
    std::unique_ptr<DynamicTableGenerator>& out) {
  // argv[0] - argv[2] are SQLite populated fields which are always present.
  PERFETTO_CHECK(argc >= 3);

  const char* created_table_name = argv[2];

  static constexpr int kExpectedDefinedArgs = 2;
  int defined_argc = argc - 3;
  if (defined_argc < kExpectedDefinedArgs) {
    return base::ErrStatus(
        "COLUMNAR_TABLE[name=%s]: number of arguments %d is less than required "
        "%d specified when constructing table",
        created_table_name, defined_argc, kExpectedDefinedArgs);
  }
  if (defined_argc > kExpectedDefinedArgs) {
    return base::ErrStatus(
        "COLUMNAR_TABLE[name=%s]: number of arguments %d is more than required "
        "%d specified when constructing table",
        created_table_name, defined_argc, kExpectedDefinedArgs);
  }

  std::string columns = RemoveDelimiters(argv[3]);
  if (columns.empty()) {
    return base::ErrStatus(
        "COLUMNAR_TABLE[name=%s]: invalid column list %s: column list "
        "must be surrounded with single quotes and be non-empty",
        created_table_name, columns.c_str());
  }

  std::string sql = RemoveDelimiters(argv[4]);
  if (sql.empty()) {
    return base::ErrStatus(
        "COLUMNAR_TABLE[name=%s]: invalid SQL: SQL must be surrounded with "
        "single quotes and be non-empty",
        created_table_name);
  }

  std::vector<sql_argument::ArgumentDefinition> defs;
  base::Status status = sql_argument::ParseArgumentDefinitions(columns, defs);
  if (!status.ok()) {
    return base::ErrStatus("COLUMNAR_TABLE[name=%s]: %s", created_table_name,
                           status.c_message());
  }

  if (defs.empty()) {
    return base::ErrStatus(
        "COLUMNAR_TABLE[name=%s]: column list must not be empty",
        created_table_name);
  }

  auto it = trace_processor->ExecuteQuery(sql);
  if (it.ColumnCount() != defs.size()) {
    return base::ErrStatus(
        "COLUMNAR_TABLE[name=%s, columns='%s']: column count %u from query "
        "does not match column count %zu from column list",
        created_table_name, columns.c_str(), it.ColumnCount(), defs.size());
  }

  for (uint32_t i = 0; i < it.ColumnCount(); ++i) {
    std::string it_col_name = it.GetColumnName(i);
    if (base::StringView(it_col_name) != defs[i].name()) {
      return base::ErrStatus(
          "COLUMNAR_TABLE[name=%s, columns='%s']: column name %s from query "
          "does not match column name %s from column list",
          created_table_name, columns.c_str(), it_col_name.c_str(),
          defs[i].name().c_str());
    }
  }

  GeneratorBuilder builder(created_table_name, pool);
  status = builder.Init(std::move(defs));
  if (!status.ok()) {
    return base::ErrStatus("COLUMNAR_TABLE[name=%s, columns='%s']: %s",
                           created_table_name, columns.c_str(),
                           status.c_message());
  }
  status = builder.PopulateFromIterator(std::move(it));
  if (!status.ok()) {
    return base::ErrStatus("COLUMNAR_TABLE[name=%s]%s", created_table_name,
                           status.c_message());
  }
  std::unique_ptr<ColumnarTableGenerator> gen = std::move(builder).Build();
  registration_tracker->OnSqlColumnarTableRegistered(created_table_name,
                                                     *gen->cached_table_);
  out = std::move(gen);
  return base::OkStatus();
}

base::Status ColumnarTableGenerator::ComputeTable(
    const std::vector<Constraint>&,
    const std::vector<Order>&,
    const BitVector&,
    std::unique_ptr<Table>& out) {
  // TODO(lalitm): if/when streaming happens, this will need significant
  // restructuring to recompute the table here.
  PERFETTO_CHECK(cached_table_);
  out.reset(new Table(cached_table_->Copy()));
  return base::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
