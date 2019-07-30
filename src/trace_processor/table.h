/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_TABLE_H_
#define SRC_TRACE_PROCESSOR_TABLE_H_

#include <vector>

#include "perfetto/base/logging.h"
#include "src/trace_processor/column.h"

namespace perfetto {
namespace trace_processor {

// A 2D array of data with strongly-typed columns.
// A Table is a wrapper around a set of data columns allowing efficient filters
// and joins with the generated |RowMap|s being shared between the columns.
// Note: unlike the SQLite concept of a "table", this class does not necessarily
// own the materialized data it points to. In that sense, it acts as both an
// SQLite "view" and "table".
class Table {
 public:
  Table();

  const Column& Get(uint32_t idx) const;

  uint32_t size() const { return Get(0).size(); }

 protected:
  std::vector<Column> columns_;

 private:
  Table(const Table&) = delete;
  Table& operator=(const Table&) = delete;

  Table(Table&&) noexcept = delete;
  Table& operator=(Table&&) = delete;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLE_H_
