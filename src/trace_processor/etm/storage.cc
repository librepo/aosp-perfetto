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

#include "src/trace_processor/etm/storage.h"

#include <cstdint>
#include <memory>

#include "perfetto/base/logging.h"
#include "src/trace_processor/etm/etm_tables_py.h"
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_engine.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto::trace_processor::etm {
namespace {
template <typename T>
void RegisterStaticTable(PerfettoSqlEngine& engine, T& t) {
  engine.RegisterStaticTable(&t, T::Name(), T::ComputeStaticSchema());
}

}  // namespace

// static
void Storage::Create(TraceStorage* storage) {
  PERFETTO_CHECK(!storage->etm_storage_.get());
  storage->etm_storage_ = std::make_unique<Storage>(storage);
}

Storage::Storage(TraceStorage* storage)
    : string_pool_(storage->mutable_string_pool()) {}
Storage::~Storage() = default;

void Storage::RegisterStaticTables(PerfettoSqlEngine& engine) {
  RegisterStaticTable(engine, etm_v4_stream_table_);
  RegisterStaticTable(engine, etm_v4_trace_table_);
  RegisterStaticTable(engine, etm_v4_sync_point_table_);
  RegisterStaticTable(engine, etm_v4_configuration_table_);
}

tables::EtmV4ConfigurationTable::Id Storage::InsertEtmV4Config(
    bool new_set,
    uint32_t cpu,
    std::unique_ptr<EtmV4Config> config) {
  auto id = etm_v4_configuration_table_
                .Insert(ToEtmV4ConfigurationRow(new_set, cpu, *config))
                .id;
  PERFETTO_CHECK(id.value == etm_v4_configurations_.size());
  etm_v4_configurations_.push_back(std::move(config));
  return id;
}

tables::EtmV4ConfigurationTable::Row Storage::ToEtmV4ConfigurationRow(
    bool new_set,
    uint32_t cpu,
    const EtmV4Config& etm_v4_config) {
  tables::EtmV4ConfigurationTable::Row row;
  if (new_set) {
    row.set_id = etm_v4_configuration_table_.row_count();
  } else {
    PERFETTO_CHECK(etm_v4_configuration_table_.row_count() > 0);
    row.set_id = etm_v4_configuration_table_
                     .FindById(tables::EtmV4ConfigurationTable::Id(
                         etm_v4_configuration_table_.row_count() - 1))
                     ->set_id();
  }
  row.cpu = cpu;
  row.cs_trace_id = etm_v4_config.getTraceID();
  row.core_profile =
      string_pool_->InternString(ToString(etm_v4_config.coreProfile()));
  row.arch_version =
      string_pool_->InternString(ToString(etm_v4_config.archVersion()));

  row.major_version = etm_v4_config.MajVersion();
  row.minor_version = etm_v4_config.MinVersion();

  row.max_speculation_depth = etm_v4_config.MaxSpecDepth();
  row.max_speculation_depth = etm_v4_config.MaxSpecDepth();

  row.bool_flags = 0;
  if (etm_v4_config.hasCycleCountI()) {
    row.bool_flags |= ETM_V4_CONFIGURATION_TABLE_FLAG_HAS_CYCLE_COUNT;
  }
  if (etm_v4_config.enabledTS()) {
    row.bool_flags |= ETM_V4_CONFIGURATION_TABLE_FLAG_TS_ENABLED;
  }

  return row;
}

const EtmV4Config* Storage::GetEtmV4Config(
    const tables::EtmV4ConfigurationTable::Id id) const {
  PERFETTO_CHECK(id.value < etm_v4_configurations_.size());
  return etm_v4_configurations_[id.value].get();
}

void Storage::AddTrace(tables::EtmV4StreamTable::Id stream_id,
                       std::optional<int64_t> start_ts,
                       util::TraceBlobViewReader data) {
  // Make sure we insert Traces for the same stream one after the other.
  PERFETTO_CHECK(stream_id.value + 1 == etm_v4_stream_table_.row_count());
  std::optional<tables::EtmV4TraceTable::ConstRowReference> last_row;
  if (etm_v4_trace_table_.row_count() > 0) {
    last_row = etm_v4_trace_table_.FindById(
        tables::EtmV4TraceTable::Id(etm_v4_trace_table_.row_count() - 1));
  }

  uint32_t set_id;
  if (!last_row) {
    set_id = 0;
  } else if (last_row->etm_stream_id() == stream_id) {
    set_id = last_row->set_id();
  } else {
    set_id = last_row->ToRowNumber().row_number();
  }
  PERFETTO_CHECK(data.start_offset() == 0);
  PERFETTO_CHECK(traces_.size() == etm_v4_trace_table_.row_count());
  etm_v4_trace_table_.Insert(
      {stream_id, set_id, start_ts, static_cast<int64_t>(data.end_offset())});
  traces_.emplace_back(std::move(data));
}

}  // namespace perfetto::trace_processor::etm
