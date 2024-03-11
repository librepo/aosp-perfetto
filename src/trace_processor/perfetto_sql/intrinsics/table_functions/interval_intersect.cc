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

#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/interval_intersect.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/proto_utils.h"
#include "perfetto/trace_processor/basic_types.h"
#include "protos/perfetto/trace_processor/metrics_impl.pbzero.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/tables_py.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::trace_processor {
namespace tables {
IntervalIntersectTable::~IntervalIntersectTable() = default;
}  // namespace tables

IntervalIntersect::IntervalIntersect() {}
IntervalIntersect::~IntervalIntersect() = default;

Table::Schema IntervalIntersect::CreateSchema() {
  return tables::IntervalIntersectTable::ComputeStaticSchema();
}

std::string IntervalIntersect::TableName() {
  return tables::IntervalIntersectTable::Name();
}

uint32_t IntervalIntersect::EstimateRowCount() {
  return 1024;
}

base::StatusOr<std::unique_ptr<Table>> IntervalIntersect::ComputeTable(
    const std::vector<SqlValue>&) {
  return base::ErrStatus("Not implemented");
}

}  // namespace perfetto::trace_processor
