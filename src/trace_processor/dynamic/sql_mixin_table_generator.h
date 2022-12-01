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

#ifndef SRC_TRACE_PROCESSOR_DYNAMIC_SQL_MIXIN_TABLE_GENERATOR_H_
#define SRC_TRACE_PROCESSOR_DYNAMIC_SQL_MIXIN_TABLE_GENERATOR_H_

#include "perfetto/trace_processor/trace_processor.h"
#include "src/trace_processor/dynamic/dynamic_table_generator.h"
#include "src/trace_processor/sqlite/sqlite_registration_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {

class SqlMixinTableGenerator : public DynamicTableGenerator {
 public:
  SqlMixinTableGenerator(std::string name, std::unique_ptr<View>);
  ~SqlMixinTableGenerator() override;

  static base::Status Create(const SqliteRegistrationTracker& tracker,
                             int argc,
                             const char* const* argv,
                             std::unique_ptr<DynamicTableGenerator>& out);

  Table::Schema CreateSchema() override { return cached_view_->schema(); }
  std::string TableName() override { return name_; }
  uint32_t EstimateRowCount() override {
    return cached_view_->EstimateRowCount();
  }
  base::Status ValidateConstraints(const QueryConstraints&) override {
    return base::OkStatus();
  }

  base::Status ComputeTable(const std::vector<Constraint>& cs,
                            const std::vector<Order>& ob,
                            const BitVector& cols_used,
                            std::unique_ptr<Table>& table) override;

 private:
  std::string name_;
  std::unique_ptr<View> cached_view_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DYNAMIC_SQL_MIXIN_TABLE_GENERATOR_H_
