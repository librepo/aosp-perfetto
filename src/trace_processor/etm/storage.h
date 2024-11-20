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

#ifndef SRC_TRACE_PROCESSOR_ETM_STORAGE_H_
#define SRC_TRACE_PROCESSOR_ETM_STORAGE_H_

#include <opencsd.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/etm/etm.h"
#include "src/trace_processor/etm/etm_tables_py.h"
#include "src/trace_processor/etm/trace.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/trace_blob_view_reader.h"

namespace perfetto::trace_processor {
class PerfettoSqlEngine;
namespace etm {

enum EtmV4ConfigurationTableFlag : uint64_t {
  ETM_V4_CONFIGURATION_TABLE_FLAG_HAS_CYCLE_COUNT = 1ull << 0,
  ETM_V4_CONFIGURATION_TABLE_FLAG_TS_ENABLED = 1ull << 1,
};

class Storage : public Destructible {
 public:
  static const Storage* Get(const TraceStorage* storage) {
    return static_cast<const Storage*>(storage->etm_storage_.get());
  }
  static Storage* Get(TraceStorage* storage) {
    return static_cast<Storage*>(storage->etm_storage_.get());
  }
  static Storage* Get(TraceProcessorContext* context) {
    return Get(context->storage.get());
  }

  explicit Storage(TraceStorage* storage);

  ~Storage() override;

  const tables::EtmV4StreamTable& etm_v4_stream_table() const {
    return etm_v4_stream_table_;
  }
  tables::EtmV4StreamTable* mutable_etm_v4_stream_table() {
    return &etm_v4_stream_table_;
  }

  const tables::EtmV4TraceTable& etm_v4_trace_table() const {
    return etm_v4_trace_table_;
  }
  tables::EtmV4TraceTable* mutable_etm_v4_trace_table() {
    return &etm_v4_trace_table_;
  }

  void AddTrace(tables::EtmV4StreamTable::Id stream_id,
                std::optional<int64_t> start_ts,
                util::TraceBlobViewReader data);

  const tables::EtmV4ConfigurationTable& etm_v4_configuration_table() const {
    return etm_v4_configuration_table_;
  }

  tables::EtmV4ConfigurationTable::Id InsertEtmV4Config(
      bool new_set,
      uint32_t cpu,
      std::unique_ptr<EtmV4Config> config);

  const EtmV4Config* GetEtmV4Config(
      const tables::EtmV4ConfigurationTable::Id id) const;

  void RegisterStaticTables(PerfettoSqlEngine& engine);

 private:
  friend void SetupContext(TraceProcessorContext*);
  static void Create(TraceStorage* storage);

  tables::EtmV4ConfigurationTable::Row ToEtmV4ConfigurationRow(
      bool new_set,
      uint32_t cpu,
      const EtmV4Config& etm_v4_config);

  StringPool* string_pool_;

  tables::EtmV4StreamTable etm_v4_stream_table_{string_pool_};
  tables::EtmV4TraceTable etm_v4_trace_table_{string_pool_};
  // Indexed by tables::EtmV4TraceTable::Id
  std::vector<Trace> traces_;
  tables::EtmV4SyncPointTable etm_v4_sync_point_table_{string_pool_};
  tables::EtmV4ConfigurationTable etm_v4_configuration_table_{string_pool_};
  // Indexed by tables::EtmV4ConfigurationTable::Id
  std::vector<std::unique_ptr<EtmV4Config>> etm_v4_configurations_;
};

}  // namespace etm
}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_ETM_STORAGE_H_
