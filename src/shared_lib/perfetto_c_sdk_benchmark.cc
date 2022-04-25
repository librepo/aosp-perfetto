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

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <benchmark/benchmark.h>

#include "perfetto/public/abi/heap_buffer.h"
#include "perfetto/public/abi/producer.h"
#include "perfetto/public/abi/tracing_session_abi.h"
#include "perfetto/public/data_source.h"
#include "perfetto/public/protozero_message.h"

PERFETTO_DS_TYPE(custom);

namespace {

/*::perfetto::protos::pbzero::TracePacket::kForTestingFieldNumber*/
#define TRACE_PACKET_FOR_TESTING 900
/*::perfetto::protos::pbzero::TestEvent::kPayloadFieldNumber*/
#define TEST_EVENT_PAYLOAD 5
/*::perfetto::protos::pbzero::TestEvent::TestPayload::kStrFieldNumber*/
#define TEST_EVENT_TEST_PAYLOAD_STR 1

constexpr char kDataSourceName[] = "com.example.custom_data_source";

struct perfetto_tracing_session_impl* StartTracing() {
  struct protozero_message_writer writer;
  struct PerfettoHeapBuffer* hb = perfetto_heap_buffer_create(&writer.writer);

  struct protozero_message cfg;
  protozero_message_init(&cfg, &writer);

  {
    struct protozero_message buffers;
    protozero_message_begin_nested(&cfg, &buffers, 1 /*buffers*/);

    protozero_message_append_type0_field(&buffers, 1 /*size_kb*/, 1024);

    protozero_message_end_nested(&cfg);
  }

  {
    struct protozero_message data_sources;
    protozero_message_begin_nested(&cfg, &data_sources, 2 /*data_sources*/);

    {
      struct protozero_message ds_cfg;
      protozero_message_begin_nested(&data_sources, &ds_cfg, 1 /*config*/);

      protozero_message_append_c_str_field(&ds_cfg, 1 /*name*/,
                                           kDataSourceName);

      protozero_message_end_nested(&data_sources);
    }

    protozero_message_end_nested(&cfg);
  }
  size_t cfg_size = perfetto_stream_writer_written(&writer.writer);
  std::unique_ptr<uint8_t[]> ser(new uint8_t[cfg_size]);
  perfetto_heap_buffer_copy_content(hb, &writer.writer, ser.get(), cfg_size);
  perfetto_heap_buffer_destroy(hb, &writer.writer);

  struct perfetto_tracing_session_impl* ts =
      perfetto_tracing_session_impl_create(PERFETTO_BACKEND_IN_PROCESS);

  perfetto_tracing_session_impl_setup(ts, ser.get(), cfg_size);

  perfetto_tracing_session_impl_start_blocking(ts);

  return ts;
}

const uint8_t* protozero_decode_varint(const uint8_t* start,
                                       const uint8_t* end,
                                       uint64_t* out_value) {
  const uint8_t* pos = start;
  uint64_t value = 0;
  for (uint32_t shift = 0; pos < end && shift < 64u; shift += 7) {
    // Cache *pos into |cur_byte| to prevent that the compiler dereferences the
    // pointer twice (here and in the if() below) due to char* aliasing rules.
    uint8_t cur_byte = *pos++;
    value |= static_cast<uint64_t>(cur_byte & 0x7f) << shift;
    if ((cur_byte & 0x80) == 0) {
      // In valid cases we get here.
      *out_value = value;
      return pos;
    }
  }
  *out_value = 0;
  return start;
}

size_t DecodePacketSizes(struct protozero_owned_buffer buf) {
  size_t ret = 0;
  const uint8_t* read_ptr = static_cast<uint8_t*>(buf.data);
  const uint8_t* end = read_ptr + buf.size;

  while (read_ptr < end) {
    uint64_t tag;
    read_ptr = protozero_decode_varint(read_ptr, end, &tag);
    const uint8_t kFieldTypeNumBits = 3;
    uint64_t type = tag & ((1 << kFieldTypeNumBits) - 1);
    uint64_t field_id = tag >> kFieldTypeNumBits;

    if (type == 0) {
      uint64_t val;
      read_ptr = protozero_decode_varint(read_ptr, end, &val);
    } else if (type == 2) {
      uint64_t len;
      read_ptr = protozero_decode_varint(read_ptr, end, &len);
      if (field_id == 1 /* packet */) {
        const uint8_t* tp_ptr = read_ptr;
        uint64_t tp_tag;

        tp_ptr = protozero_decode_varint(tp_ptr, end, &tp_tag);
        uint64_t tp_type = tp_tag & ((1 << kFieldTypeNumBits) - 1);
        uint64_t tp_field_id = tp_tag >> kFieldTypeNumBits;

        if (tp_type == 2 && tp_field_id == TRACE_PACKET_FOR_TESTING) {
          ret = len;
          break;
        }
      }
      read_ptr += len;
    } else {
      abort();
    }
  }

  free(buf.data);
  return ret;
}

void BM_CSDK_DataSource_Disabled(benchmark::State& state) {
  for (auto _ : state) {
    PERFETTO_DATA_SOURCE_TRACE(custom, ctx) {}
    benchmark::ClobberMemory();
  }
}

void BM_CSDK_DataSource_DifferentPacketSize(benchmark::State& state) {
  struct perfetto_tracing_session_impl* tracing_session = StartTracing();

  // This controls the number of times a field is added in the trace packet. It
  // controls the size of the trace packet. The PacketSize counter reports the
  // exact number.
  const size_t kNumFields = static_cast<size_t>(state.range(0));

  for (auto _ : state) {
    PERFETTO_DATA_SOURCE_TRACE(custom, ctx) {
      struct protozero_message trace_packet;
      struct protozero_message_writer writer =
          perfetto_data_source_new_packet(&ctx);
      protozero_message_init(&trace_packet, &writer);

      {
        struct protozero_message for_testing;
        protozero_message_begin_nested(&trace_packet, &for_testing,
                                       TRACE_PACKET_FOR_TESTING);
        {
          struct protozero_message payload;
          protozero_message_begin_nested(&for_testing, &payload,
                                         TEST_EVENT_PAYLOAD);
          for (size_t i = 0; i < kNumFields; i++) {
            protozero_message_append_c_str_field(
                &payload, TEST_EVENT_TEST_PAYLOAD_STR, "ABCDEFGH");
          }
          protozero_message_end_nested(&for_testing);
        }
        protozero_message_end_nested(&trace_packet);
      }

      perfetto_data_source_finish_packet(&ctx, &trace_packet);
    }
    benchmark::ClobberMemory();
  }

  perfetto_tracing_session_impl_stop_blocking(tracing_session);

  // Just compute the PacketSize counter.
  state.counters["PacketSize"] = static_cast<double>(DecodePacketSizes(
      perfetto_tracing_session_impl_read_trace_blocking(tracing_session)));

  perfetto_tracing_session_impl_delete(tracing_session);
}

}  // namespace

BENCHMARK(BM_CSDK_DataSource_Disabled);
BENCHMARK(BM_CSDK_DataSource_DifferentPacketSize)->Range(1, 1000);

int main(int argc, char** argv) {
  perfetto_producer_init(PERFETTO_BACKEND_IN_PROCESS);
  perfetto_ds_type_register(&custom, kDataSourceName);

  benchmark::Initialize(&argc, argv);
  if (benchmark::ReportUnrecognizedArguments(argc, argv))
    return 1;
  benchmark::RunSpecifiedBenchmarks();
}
