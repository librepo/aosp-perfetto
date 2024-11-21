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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_ETM_ETM_V4_STREAM_DEMULTIPLEXER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_ETM_ETM_V4_STREAM_DEMULTIPLEXER_H_

#include <opencsd.h>
#include <cstdint>
#include <memory>

#include "perfetto/ext/base/status_or.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/etm/error_logger.h"
#include "src/trace_processor/importers/perf/aux_data_tokenizer.h"
#include "src/trace_processor/importers/perf/auxtrace_info_record.h"
#include "src/trace_processor/tables/etm_tables_py.h"

namespace perfetto::trace_processor {

class TraceProcessorContext;
namespace etm {

class EtmV4Stream;

class EtmV4StreamDemultiplexer : public perf_importer::AuxDataTokenizer {
 public:
  static base::StatusOr<std::unique_ptr<perf_importer::AuxDataTokenizer>>
  Create(TraceProcessorContext* context,
         perf_importer::AuxtraceInfoRecord info);

  ~EtmV4StreamDemultiplexer() override;

  base::StatusOr<perf_importer::AuxDataStream*> InitializeAuxDataStream(
      perf_importer::AuxStream* stream) override;

  base::StatusOr<bool> TraceDataIn(const ocsd_datapath_op_t op,
                                   const ocsd_trc_index_t index,
                                   const uint32_t dataBlockSize,
                                   const uint8_t* pDataBlock,
                                   uint32_t* numBytesProcessed);

 private:
  explicit EtmV4StreamDemultiplexer(TraceProcessorContext* context);

  base::Status Init(perf_importer::AuxtraceInfoRecord info);
  base::Status InitCpu(tables::EtmV4ConfigurationTable::Id config_id);

  TraceProcessorContext* const context_;
  ocsd_demux_stats_t demux_stats_;
  ErrorLogger error_logger_;
  TraceFormatterFrameDecoder frame_decoder_;
  base::FlatHashMap<uint32_t, std::unique_ptr<EtmV4Stream>> streams_;
};

}  // namespace etm
}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_ETM_ETM_V4_STREAM_DEMULTIPLEXER_H_
