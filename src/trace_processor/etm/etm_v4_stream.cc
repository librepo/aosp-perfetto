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

#include "src/trace_processor/etm/etm_v4_stream.h"

#include <opencsd.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/etm/etm_v4_stream_demultiplexer.h"
#include "src/trace_processor/etm/storage.h"
#include "src/trace_processor/util/trace_blob_view_reader.h"

namespace perfetto::trace_processor::etm {
EtmV4Stream::EtmV4Stream(TraceProcessorContext* context,
                         EtmV4StreamDemultiplexer* frame_decoder,
                         tables::EtmV4ConfigurationTable::Id config_id)
    : context_(context),
      frame_decoder_(frame_decoder),
      etm_v4_configuration_id_(config_id) {}

EtmV4Stream::~EtmV4Stream() = default;

base::Status EtmV4Stream::Parse(perf_importer::AuxRecord aux,
                                TraceBlobView data) {
  if (!(aux.flags & PERF_AUX_FLAG_CORESIGHT_FORMAT_RAW)) {
    return frame_decoder_->FrameDataIn(std::move(data));
  }
  AddChunkToTrace(std::move(data));
  EndTrace();
  return base::OkStatus();
}

ocsd_datapath_resp_t EtmV4Stream::TraceDataIn(const ocsd_datapath_op_t op,
                                              const ocsd_trc_index_t,
                                              const uint32_t size,
                                              const uint8_t* data,
                                              uint32_t* num_bytes_processed) {
  switch (op) {
    case OCSD_OP_RESET:
      PERFETTO_CHECK(!current_trace_ || current_trace_->second.empty());
      break;

    case OCSD_OP_DATA:
      WriteToBuffer(data, size);
      *num_bytes_processed = size;
      break;

    case OCSD_OP_EOT:
      if (current_trace_) {
        FlushBuffer();
        EndTrace();
      }

      break;

    case OCSD_OP_FLUSH:
      break;
  }
  return OCSD_RESP_CONT;
}

void EtmV4Stream::OnDataLoss(uint64_t) {}

base::Status EtmV4Stream::NotifyEndOfStream() {
  PERFETTO_CHECK(etm_v4_configuration_id_.has_value());
  PERFETTO_CHECK(!current_trace_.has_value() || current_trace_->second.empty());

  if (traces_.empty()) {
    return base::OkStatus();
  }
  if (traces_.empty()) {
    return base::OkStatus();
  }
  Storage* storage = Storage::Get(context_);
  auto* trace_table = storage->mutable_etm_v4_trace_table();
  uint32_t trace_set_id = trace_table->row_count();
  auto stream_id = storage->mutable_etm_v4_stream_table()
                       ->Insert({*etm_v4_configuration_id_, trace_set_id})
                       .id;

  for (auto& entry : traces_) {
    std::optional<int64_t>& start_ts = entry.first;
    util::TraceBlobViewReader& trace = entry.second;
    storage->AddTrace(stream_id, trace_set_id, start_ts, std::move(trace));
  }
  etm_v4_configuration_id_.reset();
  return base::OkStatus();
}

base::Status EtmV4Stream::OnItraceStartRecord(
    perf_importer::ItraceStartRecord start) {
  PERFETTO_CHECK(is_stream_active());
  PERFETTO_CHECK(!current_trace_.has_value() || current_trace_->second.empty());
  std::optional<int64_t> start_ts;
  if (start.time().has_value()) {
    ASSIGN_OR_RETURN(start_ts, context_->clock_tracker->ToTraceTime(
                                   start.attr->clock_id(),
                                   static_cast<int64_t>(*start.time())));
  }

  current_trace_.emplace(std::piecewise_construct, std::make_tuple(start_ts),
                         std::make_tuple());

  return base::OkStatus();
}

void EtmV4Stream::FlushBuffer() {
  if (buffer_start_ == write_ptr_) {
    return;
  }
  auto size = static_cast<uint32_t>(write_ptr_ - buffer_start_);
  buffer_start_ = nullptr;
  write_ptr_ = nullptr;
  buffer_end_ = nullptr;
  AddChunkToTrace(TraceBlobView(std::move(buffer_), size_t(0), size));
}

void EtmV4Stream::WriteToBuffer(const uint8_t* src, uint32_t left) {
  while (left != 0) {
    if (write_ptr_ == buffer_end_) {
      FlushBuffer();
      NewBuffer();
    }

    auto size = std::min(left, static_cast<uint32_t>(buffer_end_ - write_ptr_));
    memcpy(write_ptr_, src, size);
    write_ptr_ += size;
    left -= size;
  }
}

void EtmV4Stream::NewBuffer() {
  // Make sure all data was flushed
  PERFETTO_CHECK(buffer_start_ == write_ptr_);
  buffer_.reset(new TraceBlob(TraceBlob::Allocate(kBlockSize)));
  buffer_start_ = buffer_->data();
  write_ptr_ = buffer_start_;
  buffer_end_ = write_ptr_ + buffer_->size();
}

void EtmV4Stream::AddChunkToTrace(TraceBlobView data) {
  PERFETTO_CHECK(current_trace_.has_value());
  current_trace_->second.PushBack(std::move(data));
}

void EtmV4Stream::EndTrace() {
  PERFETTO_CHECK(current_trace_.has_value());
  traces_.emplace_back(std::move(*current_trace_));
  current_trace_.reset();
}

}  // namespace perfetto::trace_processor::etm
