/*
 * Copyright (C) 2021 The Android Open Source Project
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

#include "src/trace_processor/rpc/rpc_channel.h"

#include <string.h>

#include "perfetto/ext/base/utils.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/protozero/scattered_stream_writer.h"
#include "perfetto/trace_processor/trace_processor.h"
#include "src/trace_processor/rpc/query_result_serializer.h"

#include "protos/perfetto/trace_processor/trace_processor.pbzero.h"

namespace perfetto {
namespace trace_processor {

namespace {
using FrameHdr = uint32_t;
using TraceProcessorRpc = protos::pbzero::TraceProcessorRpc;
constexpr size_t kMaxMsgSize = 64 * 1024 * 1024;

// Holds a trace_processor::TraceProcessorRpc pbzero message. Avoids extra
// heap copies by doing direct scattered calls from the fragmented heap buffer
// onto the Listener interface (which needs to deal with arbitrarily fragmented
// byte streams anyways).
class ReplyProto {
 public:
  ReplyProto(int64_t seq, int method);
  ReplyProto(const ReplyProto&) = delete;
  ReplyProto& operator=(const ReplyProto&) = delete;
  TraceProcessorRpc* operator->() { return &msg_; }
  void Send(RpcChannel::ReplyFunction);

 private:
  uint8_t* size_hdr_ = nullptr;
  protozero::ScatteredHeapBuffer buf_;
  protozero::ScatteredStreamWriter writer_;
  protozero::RootMessage<TraceProcessorRpc> msg_;
};

// TODO think about the 256K.
ReplyProto::ReplyProto(int64_t seq, int m)
    : buf_(256 * 1024, kMaxMsgSize), writer_(&buf_) {
  buf_.set_writer(&writer_);
  size_hdr_ = writer_.ReserveBytes(sizeof(FrameHdr));
  msg_.Reset(&writer_);
  msg_.set_seq(seq);
  msg_.set_response(static_cast<TraceProcessorRpc::TraceProcessorMethod>(m));
}

void ReplyProto::Send(RpcChannel::ReplyFunction reply_fn) {
  FrameHdr size = msg_.Finalize();
  memcpy(size_hdr_, base::AssumeLittleEndian(&size), sizeof(FrameHdr));

  for (const auto& slice : buf_.GetSlices()) {
    auto range = slice.GetUsedRange();
    reply_fn(range.begin, static_cast<uint32_t>(range.size()));
  }
}


// TODO(primiano): remove once the columnar-oriented query result is gone.
void SeriailzeRawQueryResult(TraceProcessor::Iterator it, protos::pbzero::RawQueryResult* result) {
  using ColumnValues = protos::pbzero::RawQueryResult::ColumnValues;
  using ColumnDesc = protos::pbzero::RawQueryResult::ColumnDesc;

  // This vector contains a standalone protozero message per column. The problem
  // it's solving is the following: (i) sqlite iterators are row-based; (ii) the
  // RawQueryResult proto is column-based (that was a poor design choice we
  // should revisit at some point); (iii) the protozero API doesn't allow to
  // begin a new nested message before the previous one is completed.
  // In order to avoid the interleaved-writing, we write each column in a
  // dedicated heap buffer and then we merge all the column data at the end,
  // after having iterated all rows.
  std::vector<protozero::HeapBuffered<ColumnValues>> cols(it.ColumnCount());

  // This constexpr is to avoid ODR-use of protozero constants which are only
  // declared but not defined. Putting directly UNKONWN in the vector ctor
  // causes a linker error in the WASM toolchain.
  static constexpr auto kUnknown = ColumnDesc::UNKNOWN;
  std::vector<ColumnDesc::Type> col_types(it.ColumnCount(), kUnknown);
  uint32_t rows = 0;

  for (; it.Next(); ++rows) {
    for (uint32_t col_idx = 0; col_idx < it.ColumnCount(); ++col_idx) {
      auto& col = cols[col_idx];
      auto& col_type = col_types[col_idx];

      using SqlValue = trace_processor::SqlValue;
      auto cell = it.Get(col_idx);
      if (col_type == ColumnDesc::UNKNOWN) {
        switch (cell.type) {
          case SqlValue::Type::kLong:
            col_type = ColumnDesc::LONG;
            break;
          case SqlValue::Type::kString:
            col_type = ColumnDesc::STRING;
            break;
          case SqlValue::Type::kDouble:
            col_type = ColumnDesc::DOUBLE;
            break;
          case SqlValue::Type::kBytes:
            col_type = ColumnDesc::STRING;
            break;
          case SqlValue::Type::kNull:
            break;
        }
      }

      // If either the column type is null or we still don't know the type,
      // just add null values to all the columns.
      if (cell.type == SqlValue::Type::kNull ||
          col_type == ColumnDesc::UNKNOWN) {
        col->add_long_values(0);
        col->add_string_values("[NULL]");
        col->add_double_values(0);
        col->add_is_nulls(true);
        continue;
      }

      // Cast the sqlite value to the type of the column.
      switch (col_type) {
        case ColumnDesc::LONG:
          PERFETTO_CHECK(cell.type == SqlValue::Type::kLong ||
                         cell.type == SqlValue::Type::kDouble);
          if (cell.type == SqlValue::Type::kLong) {
            col->add_long_values(cell.long_value);
          } else /* if (cell.type == SqlValue::Type::kDouble) */ {
            col->add_long_values(static_cast<int64_t>(cell.double_value));
          }
          col->add_is_nulls(false);
          break;
        case ColumnDesc::STRING: {
          if (cell.type == SqlValue::Type::kBytes) {
            col->add_string_values("<bytes>");
          } else {
            PERFETTO_CHECK(cell.type == SqlValue::Type::kString);
            col->add_string_values(cell.string_value);
          }
          col->add_is_nulls(false);
          break;
        }
        case ColumnDesc::DOUBLE:
          PERFETTO_CHECK(cell.type == SqlValue::Type::kLong ||
                         cell.type == SqlValue::Type::kDouble);
          if (cell.type == SqlValue::Type::kLong) {
            col->add_double_values(static_cast<double>(cell.long_value));
          } else /* if (cell.type == SqlValue::Type::kDouble) */ {
            col->add_double_values(cell.double_value);
          }
          col->add_is_nulls(false);
          break;
        case ColumnDesc::UNKNOWN:
          PERFETTO_FATAL("Handled in if statement above.");
      }
    }  // for(col)
  }    // for(row)

  // Write the column descriptors.
  for (uint32_t col_idx = 0; col_idx < it.ColumnCount(); ++col_idx) {
    auto* descriptor = result->add_column_descriptors();
    std::string col_name = it.GetColumnName(col_idx);
    descriptor->set_name(col_name.data(), col_name.size());
    descriptor->set_type(col_types[col_idx]);
  }

  // Merge the column values.
  for (uint32_t col_idx = 0; col_idx < it.ColumnCount(); ++col_idx) {
    std::vector<uint8_t> col_data = cols[col_idx].SerializeAsArray();
    result->AppendBytes(protos::pbzero::RawQueryResult::kColumnsFieldNumber,
                        col_data.data(), col_data.size());
  }

  util::Status status = it.Status();
  result->set_num_records(rows);
  if (!status.ok())
    result->set_error(status.c_message());
  PERFETTO_DLOG("[RPC] RawQuery > %d rows (err: %s)", rows, status.ok() ? "<none>" : status.c_message());
}

}  // namespace

RpcChannel::RpcChannel(RpcChannel::ReplyFunction reply_fn)
    : reply_fn_(reply_fn), tp_(TraceProcessor::CreateInstance(Config())) {}

void RpcChannel::Send(const void* data_void, size_t len) {
  const uint8_t* data = static_cast<const uint8_t*>(data_void);
  if (len >= sizeof(FrameHdr) && rxbuf_.empty()) {
    // Fastpath check: in many cases, the underlying stream will effectively
    // preserve the atomicity of messages (at least for small enough messages).
    // In this case we can avoid the extra rxbuf_ roundtrip.
    FrameHdr frame_size = 0;
    memcpy(&frame_size, base::AssumeLittleEndian(data), sizeof(frame_size));
    if (len == sizeof(FrameHdr) + frame_size) {
      OnMessage(data + sizeof(FrameHdr), len - sizeof(FrameHdr));
      return;
    }
  }

  size_t old_size = rxbuf_.size();
  rxbuf_.resize(old_size + len);
  memcpy(&rxbuf_[old_size], data, len);
  for (;;) {
    if (rxbuf_.size() < sizeof(FrameHdr))
      break;  // Not enough data even for the header of a message.
    FrameHdr frame_size = 0;
    memcpy(&frame_size, base::AssumeLittleEndian(rxbuf_.data()),
           sizeof(frame_size));
    PERFETTO_CHECK(frame_size <= kMaxMsgSize);
    const size_t outer_frame_size = sizeof(frame_size) + frame_size;
    if (rxbuf_.size() < outer_frame_size)
      break;  // The message is still incomplete.
    OnMessage(data + sizeof(FrameHdr), len - sizeof(FrameHdr));
    rxbuf_.erase(rxbuf_.begin(),
                 rxbuf_.begin() + static_cast<intptr_t>(outer_frame_size));
  }
}

void RpcChannel::OnMessage(const uint8_t* data, size_t len) {
  // TODO think about reentrancy.
  TraceProcessorRpc::Decoder msg(data, len);
  if (msg.seq() != rx_seq_id_ + 1) {
    PERFETTO_FATAL("RPC request out of order. Expected %" PRId64
                   ", got %" PRId64,
                   rx_seq_id_ + 1, msg.seq());
  }
  rx_seq_id_ = msg.seq();

  // The static cast is to prevent that the compiler assumes that no other
  // enum values are feasible and optimize away the last branch (which is
  // incorrect if the other end of the channel is runninig a newer version).
  const int req = static_cast<int>(msg.request());
  PERFETTO_DLOG("RPC req id=%lld t=%d (%zu)", rx_seq_id_, req, len);  // DNS
  if (req == TraceProcessorRpc::TPM_APPEND_TRACE_DATA) {
    auto span = msg.append_trace_data();
    std::unique_ptr<uint8_t[]> buf(new uint8_t[span.size]);
    memcpy(buf.get(), span.data, span.size);
    auto status = tp_->Parse(std::move(buf), span.size);
    total_bytes_parsed_ += static_cast<int64_t>(span.size);

    ReplyProto reply(++tx_seq_id_, msg.request());
    auto* res = reply->set_append_result();
    res->set_total_bytes_parsed(total_bytes_parsed_);
    if (!status.ok())
      res->set_error(status.message());
    reply.Send(reply_fn_);
  } else if (req == TraceProcessorRpc::TPM_FINALIZE_TRACE_DATA) {
    tp_->NotifyEndOfFile();
    ReplyProto reply(++tx_seq_id_, msg.request());
    reply.Send(reply_fn_);
  } else if (req == TraceProcessorRpc::TPM_QUERY_RAW_DEPRECATED) {
    protos::pbzero::RawQueryArgs::Decoder query(msg.raw_query_args());
    auto q = query.sql_query().ToStdString();
    PERFETTO_DLOG("RPC Query: %zu |%s|", q.size(), q.c_str());
    auto it = tp_->ExecuteQuery(query.sql_query().ToStdString(),
                                static_cast<int64_t>(query.time_queued_ns()));
    ReplyProto reply(++tx_seq_id_, msg.request());
    SeriailzeRawQueryResult(std::move(it), reply->set_raw_query_result());
    reply.Send(reply_fn_);
  } else if (req == TraceProcessorRpc::TPM_QUERY_STREAMING) {
    protos::pbzero::RawQueryArgs::Decoder query(msg.query_args());
    auto it = tp_->ExecuteQuery(query.sql_query().ToStdString(),
                                static_cast<int64_t>(query.time_queued_ns()));
    QueryResultSerializer serializer(std::move(it));
    std::vector<uint8_t> res;
    for (bool has_more = true; has_more;) {
      ReplyProto reply(++tx_seq_id_, msg.request());
      has_more = serializer.Serialize(&res);
      // TODO optimize this. Also mind 64bit alignment (not sure if here or in
      // the seriailizer)
      reply->AppendBytes(TraceProcessorRpc::kQueryResultFieldNumber, res.data(),
                         res.size());
      res.clear();
      reply.Send(reply_fn_);
    }
  } else if (req == TraceProcessorRpc::TPM_COMPUTE_METRIC) {
    ReplyProto reply(++tx_seq_id_, msg.request());
    auto* res = reply->set_metric_result();
    res->set_metrics("");
    res->set_metrics_as_prototext("");
    reply.Send(reply_fn_);
    // TODO fill here.
  }
}

}  // namespace trace_processor
}  // namespace perfetto
