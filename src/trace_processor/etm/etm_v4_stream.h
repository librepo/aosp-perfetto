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

#ifndef SRC_TRACE_PROCESSOR_ETM_ETM_V4_STREAM_H_
#define SRC_TRACE_PROCESSOR_ETM_ETM_V4_STREAM_H_

#include <opencsd.h>
#include <cstdint>
#include <optional>

#include "perfetto/base/status.h"
#include "perfetto/trace_processor/ref_counted.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/etm/etm_tables_py.h"
#include "src/trace_processor/importers/common/trace_parser.h"
#include "src/trace_processor/importers/perf/aux_data_tokenizer.h"
#include "src/trace_processor/importers/perf/perf_data_tokenizer.h"
#include "src/trace_processor/util/trace_blob_view_reader.h"

namespace perfetto::trace_processor {
class TraceProcessorContext;
namespace etm {

class EtmV4StreamDemultiplexer;

class EtmV4Stream : public perf_importer::AuxDataStream, public ITrcDataIn {
 public:
  EtmV4Stream(TraceProcessorContext* context,
              EtmV4StreamDemultiplexer* frame_decoder,
              tables::EtmV4ConfigurationTable::Id config_id);

  ~EtmV4Stream() override;

  ocsd_datapath_resp_t TraceDataIn(const ocsd_datapath_op_t op,
                                   const ocsd_trc_index_t index,
                                   const uint32_t dataBlockSize,
                                   const uint8_t* pDataBlock,
                                   uint32_t* numBytesProcessed) override;

  base::Status Parse(perf_importer::AuxRecord aux, TraceBlobView data) override;

  void OnDataLoss(uint64_t) override;
  base::Status NotifyEndOfStream() override;

  base::Status OnItraceStartRecord(
      perf_importer::ItraceStartRecord start) override;

 private:
  static constexpr uint32_t kBlockSize = 16ul * 1024 * 1024;

  void WriteToBuffer(const uint8_t* src, uint32_t size);
  void FlushBuffer();
  void NewBuffer();

  bool is_stream_active() const { return etm_v4_configuration_id_.has_value(); }

  void AddChunkToTrace(TraceBlobView data);
  void EndTrace();

  TraceProcessorContext* const context_;
  EtmV4StreamDemultiplexer* const frame_decoder_;
  RefPtr<TraceBlob> buffer_;
  uint8_t* buffer_start_ = nullptr;
  uint8_t* write_ptr_ = nullptr;
  uint8_t* buffer_end_ = nullptr;

  std::optional<tables::EtmV4ConfigurationTable::Id> etm_v4_configuration_id_;
  std::optional<std::pair<std::optional<int64_t>, util::TraceBlobViewReader>>
      current_trace_;
  std::list<std::pair<std::optional<int64_t>, util::TraceBlobViewReader>>
      traces_;
};

}  // namespace etm
}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_ETM_ETM_V4_STREAM_H_
