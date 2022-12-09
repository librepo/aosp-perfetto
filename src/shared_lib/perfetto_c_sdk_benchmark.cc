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

#include <memory>

#include <benchmark/benchmark.h>

#include "perfetto/public/abi/heap_buffer.h"
#include "perfetto/public/abi/producer.h"
#include "perfetto/public/abi/tracing_session_abi.h"
#include "perfetto/public/data_source.h"
#include "perfetto/public/pb_msg.h"
#include "perfetto/public/te_category_macros.h"
#include "perfetto/public/te_macros.h"
#include "perfetto/public/track_event.h"

PERFETTO_DS_TYPE(custom);

#define BENCHMARK_CATEGORIES(C, G) C(benchmark_cat, "benchmark", "")

PERFETTO_TE_CATEGORIES_DEFINE(BENCHMARK_CATEGORIES)

namespace {

/*::perfetto::protos::pbzero::TracePacket::kForTestingFieldNumber*/
#define TRACE_PACKET_FOR_TESTING 900
/*::perfetto::protos::pbzero::TestEvent::kPayloadFieldNumber*/
#define TEST_EVENT_PAYLOAD 5
/*::perfetto::protos::pbzero::TestEvent::TestPayload::kStrFieldNumber*/
#define TEST_EVENT_TEST_PAYLOAD_STR 1

constexpr char kDataSourceName[] = "com.example.custom_data_source";

struct PerfettoTracingSessionImpl* StartTracing(const char* data_source_name) {
  struct PerfettoPbMsgWriter writer;
  struct PerfettoHeapBuffer* hb = PerfettoHeapBufferCreate(&writer.writer);

  struct PerfettoPbMsg cfg;
  PerfettoPbMsgInit(&cfg, &writer);

  {
    struct PerfettoPbMsg buffers;
    PerfettoPbMsgBeginNested(&cfg, &buffers, 1 /*buffers*/);

    PerfettoPbMsgAppendType0Field(&buffers, 1 /*size_kb*/, 1024);

    PerfettoPbMsgEndNested(&cfg);
  }

  {
    struct PerfettoPbMsg data_sources;
    PerfettoPbMsgBeginNested(&cfg, &data_sources, 2 /*data_sources*/);

    {
      struct PerfettoPbMsg ds_cfg;
      PerfettoPbMsgBeginNested(&data_sources, &ds_cfg, 1 /*config*/);

      PerfettoPbMsgAppendCStrField(&ds_cfg, 1 /*name*/, data_source_name);

      PerfettoPbMsgEndNested(&data_sources);
    }

    PerfettoPbMsgEndNested(&cfg);
  }
  size_t cfg_size = PerfettoStreamWriterWritten(&writer.writer);
  std::unique_ptr<uint8_t[]> ser(new uint8_t[cfg_size]);
  PerfettoHeapBufferCopyContent(hb, &writer.writer, ser.get(), cfg_size);
  PerfettoHeapBufferDestroy(hb, &writer.writer);

  struct PerfettoTracingSessionImpl* ts =
      PerfettoTracingSessionImplCreate(PERFETTO_BACKEND_IN_PROCESS);

  PerfettoTracingSessionImplSetup(ts, ser.get(), cfg_size);

  PerfettoTracingSessionImplStartBlocking(ts);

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

size_t DecodePacketSizes(void* buf, size_t size) {
  size_t ret = 0;
  const uint8_t* read_ptr = static_cast<uint8_t*>(buf);
  const uint8_t* end = read_ptr + size;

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

  return ret;
}

void BM_CSDK_DataSource_Disabled(benchmark::State& state) {
  for (auto _ : state) {
    PERFETTO_DS_TYPE_TRACE(custom, ctx) {}
    benchmark::ClobberMemory();
  }
}

void BM_CSDK_DataSource_DifferentPacketSize(benchmark::State& state) {
  struct PerfettoTracingSessionImpl* tracing_session =
      StartTracing(kDataSourceName);

  // This controls the number of times a field is added in the trace packet. It
  // controls the size of the trace packet. The PacketSize counter reports the
  // exact number.
  const size_t kNumFields = static_cast<size_t>(state.range(0));

  for (auto _ : state) {
    PERFETTO_DS_TYPE_TRACE(custom, ctx) {
      struct PerfettoPbMsg trace_packet;
      struct PerfettoPbMsgWriter writer = PerfettoDsTypeTracerNewPacket(&ctx);
      PerfettoPbMsgInit(&trace_packet, &writer);

      {
        struct PerfettoPbMsg for_testing;
        PerfettoPbMsgBeginNested(&trace_packet, &for_testing,
                                 TRACE_PACKET_FOR_TESTING);
        {
          struct PerfettoPbMsg payload;
          PerfettoPbMsgBeginNested(&for_testing, &payload, TEST_EVENT_PAYLOAD);
          for (size_t i = 0; i < kNumFields; i++) {
            PerfettoPbMsgAppendCStrField(&payload, TEST_EVENT_TEST_PAYLOAD_STR,
                                         "ABCDEFGH");
          }
          PerfettoPbMsgEndNested(&for_testing);
        }
        PerfettoPbMsgEndNested(&trace_packet);
      }
      PerfettoDsTypeTracerFinishPacket(&ctx, &trace_packet);
    }
    benchmark::ClobberMemory();
  }

  PerfettoTracingSessionImplStopBlocking(tracing_session);

  std::vector<uint8_t> data;

  PerfettoTracingSessionImplReadTraceBlocking(
      tracing_session,
      [](struct PerfettoTracingSessionImpl*, const void* trace_data,
         size_t size, bool, void* user_arg) {
        std::vector<uint8_t>& dst =
            *static_cast<std::vector<uint8_t>*>(user_arg);
        auto* src = static_cast<const uint8_t*>(trace_data);
        dst.insert(dst.end(), src, src + size);
      },
      &data);
  // Just compute the PacketSize counter.
  state.counters["PacketSize"] =
      static_cast<double>(DecodePacketSizes(data.data(), data.size()));

  PerfettoTracingSessionImplDelete(tracing_session);
}

void BM_CSDK_TeDisabled(benchmark::State& state) {
  while (state.KeepRunning()) {
    PERFETTO_TE(benchmark_cat, PERFETTO_TE_SLICE_BEGIN("DisabledEvent"));
    benchmark::ClobberMemory();
  }
}

void BM_CSDK_TeBasic(benchmark::State& state) {
  struct PerfettoTracingSessionImpl* tracing_session =
      StartTracing("track_event");

  while (state.KeepRunning()) {
    PERFETTO_TE(benchmark_cat, PERFETTO_TE_SLICE_BEGIN("Event"));
    benchmark::ClobberMemory();
  }

  PerfettoTracingSessionImplStopBlocking(tracing_session);

  // XXX check that it's not empty.

  PerfettoTracingSessionImplDelete(tracing_session);
}

void BM_CSDK_TeDebugAnnotations(benchmark::State& state) {
  struct PerfettoTracingSessionImpl* tracing_session =
      StartTracing("track_event");

  while (state.KeepRunning()) {
    PERFETTO_TE(benchmark_cat, PERFETTO_TE_SLICE_BEGIN("Event"),
                PERFETTO_TE_ARG_UINT64("value", 42));
    benchmark::ClobberMemory();
  }

  PerfettoTracingSessionImplStopBlocking(tracing_session);

  // XXX check that it's not empty.

  PerfettoTracingSessionImplDelete(tracing_session);
}

void BM_CSDK_TeLlDisabled(benchmark::State& state) {
  while (state.KeepRunning()) {
    PERFETTO_TE(benchmark_cat, PERFETTO_TE_SLICE_BEGIN("DisabledEvent"),
                PERFETTO_TE_FORCE_LL());
    benchmark::ClobberMemory();
  }
}

void BM_CSDK_TeLlBasic(benchmark::State& state) {
  struct PerfettoTracingSessionImpl* tracing_session =
      StartTracing("track_event");

  while (state.KeepRunning()) {
    PERFETTO_TE(benchmark_cat, PERFETTO_TE_SLICE_BEGIN("Event"),
                PERFETTO_TE_FORCE_LL());
    benchmark::ClobberMemory();
  }

  PerfettoTracingSessionImplStopBlocking(tracing_session);

  // XXX check that it's not empty.

  PerfettoTracingSessionImplDelete(tracing_session);
}

void BM_CSDK_TeLlDebugAnnotations(benchmark::State& state) {
  struct PerfettoTracingSessionImpl* tracing_session =
      StartTracing("track_event");

  while (state.KeepRunning()) {
    PERFETTO_TE(benchmark_cat, PERFETTO_TE_SLICE_BEGIN("Event"),
                PERFETTO_TE_ARG_UINT64("value", 42), PERFETTO_TE_FORCE_LL());
    benchmark::ClobberMemory();
  }

  PerfettoTracingSessionImplStopBlocking(tracing_session);

  // XXX check that it's not empty.

  PerfettoTracingSessionImplDelete(tracing_session);
}

}  // namespace

BENCHMARK(BM_CSDK_DataSource_Disabled);
BENCHMARK(BM_CSDK_DataSource_DifferentPacketSize)->Range(1, 1000);
BENCHMARK(BM_CSDK_DataSource_Disabled);
BENCHMARK(BM_CSDK_TeDisabled);
BENCHMARK(BM_CSDK_TeBasic);
BENCHMARK(BM_CSDK_TeDebugAnnotations);
BENCHMARK(BM_CSDK_TeLlDisabled);
BENCHMARK(BM_CSDK_TeLlBasic);
BENCHMARK(BM_CSDK_TeLlDebugAnnotations);

int main(int argc, char** argv) {
  PerfettoProducerInit(PERFETTO_BACKEND_IN_PROCESS);
  PerfettoDsTypeRegister(&custom, kDataSourceName, PerfettoDsTypeNoCallbacks());
  PerfettoTeInit();
  PERFETTO_TE_REGISTER_CATEGORIES(BENCHMARK_CATEGORIES);

  benchmark::Initialize(&argc, argv);
  if (benchmark::ReportUnrecognizedArguments(argc, argv))
    return 1;
  benchmark::RunSpecifiedBenchmarks();
}
