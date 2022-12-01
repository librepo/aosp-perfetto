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

#include "src/trace_processor/dynamic/sql_mixin_table_generator.h"

#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/string_utils.h"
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

struct ParseArgResult {
  struct Column {
    std::string name;
    std::string as_name;
  };
  struct ColumnPointer {
    std::string table;
    std::string column;
  };
  std::string table_name;
  std::vector<Column> columns;
  base::Optional<ColumnPointer> using_column;
};

base::Status ParseColumn(const std::string& raw_col,
                         ParseArgResult::Column& col) {
  std::string using_token = " as ";

  size_t as_start = base::ToLower(raw_col).find(using_token);
  col.name = raw_col.substr(0, as_start);

  if (as_start == std::string::npos) {
    return base::OkStatus();
  }

  col.as_name = raw_col.substr(as_start + using_token.size());
  return base::OkStatus();
}

base::Status ParseUsingColumn(
    const std::string& raw_using_col,
    base::Optional<ParseArgResult::ColumnPointer>& using_col) {
  size_t table_col_split = raw_using_col.find('.');
  if (table_col_split == std::string::npos) {
    return base::ErrStatus("unable to parse column name %s",
                           raw_using_col.c_str());
  }
  using_col =
      ParseArgResult::ColumnPointer{raw_using_col.substr(0, table_col_split),
                                    raw_using_col.substr(table_col_split + 1)};
  return base::OkStatus();
}

base::Status ParseArg(base::StringView raw_arg, ParseArgResult& result) {
  std::string arg = RemoveDelimiters(raw_arg);

  size_t col_start = arg.find('[');
  if (col_start == std::string::npos) {
    return base::ErrStatus("unable to find start of column list");
  }
  result.table_name = arg.substr(0, col_start);

  size_t col_end = arg.find(']', col_start);
  if (col_start == std::string::npos) {
    return base::ErrStatus("unable to find end of column list");
  }

  size_t col_count = col_end - (col_start + 1);
  std::string raw_cols = arg.substr(col_start + 1, col_count);
  for (const auto& raw_col : base::SplitString(raw_cols, ",")) {
    result.columns.emplace_back();
    RETURN_IF_ERROR(ParseColumn(raw_col, result.columns.back()));
  }

  std::string using_token = " using ";
  size_t using_start = base::ToLower(arg).find(using_token, col_end);
  if (using_start == std::string::npos) {
    return base::OkStatus();
  }

  std::string using_col = arg.substr(using_start + using_token.size());
  return ParseUsingColumn(using_col, result.using_column);
}

struct ViewArgs {
  const Table* root_table;
  std::string root_table_name;
  std::vector<View::JoinTable> joins;
  std::vector<View::OutputColumn> columns;
};

base::Status VerifyArgsAndCreateViewArgs(
    const SqliteRegistrationTracker& tracker,
    const std::vector<ParseArgResult>& args,
    ViewArgs& out) {
  PERFETTO_DCHECK(!args.empty());

  // The first arg should always be the "root" table which shouldn't have
  // any "using" clause.
  const ParseArgResult& root = args.front();
  if (root.using_column) {
    return base::ErrStatus(
        "table %s cannot specify using clause '%s.%s'", root.table_name.c_str(),
        root.using_column->table.c_str(), root.using_column->column.c_str());
  }

  auto find_table = [&tracker](const std::string& table_name,
                               const Table*& table_out) {
    base::Optional<SqliteRegistrationTracker::TableLike> root_table_like =
        tracker.GetTableLikeByName(table_name);
    if (!root_table_like) {
      return base::ErrStatus(
          "table %s cannot be found. Only tables built-into trace "
          "processor are supported. Tables created with CREATE TABLE and "
          "COLUMNAR_TABLE are *not* supported.",
          table_name.c_str());
    }
    table_out = &root_table_like->table();
    return base::OkStatus();
  };

  // Setup the root table.
  out.root_table_name = root.table_name;
  RETURN_IF_ERROR(find_table(root.table_name, out.root_table));

  // Setup all the joins.
  for (uint32_t i = 1; i < args.size(); ++i) {
    const ParseArgResult& arg = args[i];
    if (!arg.using_column) {
      return base::ErrStatus("table %s must specify a using clause",
                             arg.table_name.c_str());
    }
    const Table* table = nullptr;
    RETURN_IF_ERROR(find_table(arg.table_name, table));
    out.joins.emplace_back(
        View::JoinTable{table, arg.table_name, "id", arg.using_column->table,
                        arg.using_column->column, View::JoinFlag::kNoFlag});
  }

  // Setup the output columns.
  for (const auto& arg : args) {
    for (const auto& col : arg.columns) {
      const std::string& exposed_name =
          col.as_name.empty() ? col.name : col.as_name;
      out.columns.emplace_back(
          View::OutputColumn{exposed_name, arg.table_name, col.name});
    }
  }
  return base::OkStatus();
}

}  // namespace

SqlMixinTableGenerator::SqlMixinTableGenerator(
    std::string name,
    std::unique_ptr<View> cached_view)
    : name_(std::move(name)), cached_view_(std::move(cached_view)) {}

SqlMixinTableGenerator::~SqlMixinTableGenerator() = default;

base::Status SqlMixinTableGenerator::Create(
    const SqliteRegistrationTracker& tracker,
    int argc,
    const char* const* argv,
    std::unique_ptr<DynamicTableGenerator>& out) {
  // argv[0] - argv[2] are SQLite populated fields which are always present.
  PERFETTO_CHECK(argc >= 3);

  const char* created_table_name = argv[2];

  static constexpr int kMinDefinedArgc = 2;
  int defined_argc = argc - 3;
  if (defined_argc < kMinDefinedArgc) {
    return base::ErrStatus(
        "MIXIN_TABLE[name=%s]: number of arguments %d is less than required "
        "%d specified when constructing table",
        created_table_name, defined_argc, kMinDefinedArgc);
  }

  // Deal with the syntax of all the arguments.
  std::vector<ParseArgResult> parsed_args;
  for (int i = 3; i < argc; ++i) {
    parsed_args.emplace_back();
    base::Status status = ParseArg(argv[i], parsed_args.back());
    if (!status.ok()) {
      return base::ErrStatus("MIXIN_TABLE[name=%s, arg='%s']: %s",
                             created_table_name, argv[i], status.c_message());
    }
  }

  // Now deal with the semantics of all the arguments.
  ViewArgs view_args;
  base::Status status =
      VerifyArgsAndCreateViewArgs(tracker, parsed_args, view_args);
  if (!status.ok()) {
    return base::ErrStatus("MIXIN_TABLE[name=%s]: %s", created_table_name,
                           status.c_message());
  }

  // TODO(lalitm): if/when streaming happens, this will need significant
  // restructuring to recompute the view here.
  std::unique_ptr<View> cached_view(new View());
  status = View::Create(view_args.root_table, view_args.root_table_name,
                        std::move(view_args.joins),
                        std::move(view_args.columns), cached_view.get());
  if (!status.ok()) {
    return base::ErrStatus("MIXIN_TABLE[name=%s]: %s", created_table_name,
                           status.c_message());
  }
  out.reset(
      new SqlMixinTableGenerator(created_table_name, std::move(cached_view)));

  return base::OkStatus();
}

base::Status SqlMixinTableGenerator::ComputeTable(
    const std::vector<Constraint>& cs,
    const std::vector<Order>& ob,
    const BitVector& cols_used,
    std::unique_ptr<Table>& out) {
  // TODO(lalitm): if/when streaming happens, this will need significant
  // restructuring to recompute the view here.
  PERFETTO_CHECK(cached_view_);
  out.reset(new Table(cached_view_->Query(cs, ob, cols_used)));
  return base::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
