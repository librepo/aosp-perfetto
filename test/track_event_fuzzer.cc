#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>

#include "perfetto/tracing/tracing.h"
#include "perfetto/tracing/track_event.h"
#include "protos/perfetto/config/data_source_config.gen.h"
#include "protos/perfetto/config/trace_config.gen.h"
#include "protos/perfetto/trace/trace.pb.h"

namespace perfetto {
namespace track_event_fuzz {
namespace {

// See CreateFuzzData for the data we create out of the provided input.
constexpr size_t kMinSizeInBytes = 4 + 1 + 1 + 1;

struct FuzzData {
  int64_t num_track_events = 0;
  uint8_t buffer_in_mb = 0;
  std::string cat = "";
  std::string name = "";
};

// Given a pointer create a string of |size| starting from the element at
// |*data|.
std::string MakeString(const uint8_t* data, size_t size) {
  std::stringstream result;
  for (size_t i = 0; i < size; ++i) {
    result << reinterpret_cast<unsigned char>(data[i]);
  }
  return result.str();
}

FuzzData CreateFuzzData(const uint8_t* data, size_t size) {
  FuzzData result;
  size_t idx = 0;
  // Consume the first four bytes to generate a int32_t integer (we place it in
  // a int64_t to ensure we don't generate a negative number).
  idx += 4;
  result.num_track_events =
      (data[0] << 0) | (data[1] << 8) | (data[2] << 16) | (data[3] << 24);

  // Consume one byte to set the buffer size (maximum of 256 MB buffer). Also if
  // this byte happens to be zero we need some space at minimum so assign a 1 MB
  // buffer.
  result.buffer_in_mb = data[idx++];
  if (result.buffer_in_mb == 0) {
    result.buffer_in_mb = 1;
  }

  // Divide the remaining size into two equal parts (if any remainder we give it
  // to name for no real reason). We need the resulting string to be at least 1
  // char each so at minimum we consume 2 bytes here (if input is
  // kMinSizeInBytes).
  size_t string_length = (size - 4) / 2;
  size_t string_length_remainder = (size - 4) % 2;
  result.cat = MakeString(&data[idx], string_length);
  idx += string_length;
  result.name = MakeString(&data[idx], string_length + string_length_remainder);
  idx += string_length + string_length_remainder;
  return result;
}

int ValidateRawTrace(const std::vector<char>& raw_trace,
                     int64_t num_track_events) {
  perfetto::protos::Trace trace;
  if (!trace.ParseFromArray(raw_trace.data(), int(raw_trace.size()))) {
    PERFETTO_DLOG("Failed to parse trace from raw_trace");
    return 2;
  }
  uint64_t total = 0;
  for (const auto& packet : trace.packet()) {
    if (packet.has_track_event()) {
      ++total;
    }
  }
  if (static_cast<uint64_t>(num_track_events) != total / 2 || total % 2 != 0) {
    PERFETTO_DLOG("Received %" PRIu64 " but expected %" PRIu64 " track events.",
                  total, static_cast<uint64_t>(num_track_events) * 2u);
    return 3;
  }
  return 0;
}

bool InitializeInProcessTracing() {
  perfetto::TracingInitArgs args;
  args.backends |= perfetto::BackendType::kInProcessBackend;
  perfetto::Tracing::Initialize(args);
  perfetto::TrackEvent::Initialize();
  return true;
}

perfetto::TraceConfig CreateTrackEventTraceConfig(const std::string& cat,
                                                  uint8_t buffer_in_mb) {
  perfetto::TraceConfig cfg;
  cfg.set_duration_ms(500);
  cfg.add_buffers()->set_size_kb(1024 * buffer_in_mb);
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name("track_event");
  ds_cfg->set_legacy_config(cat);
  return cfg;
}

int FuzzTrackEvent(const uint8_t* data, size_t size) {
  if (size < kMinSizeInBytes) {
    return 0;
  }
  static bool inited = InitializeInProcessTracing();
  const FuzzData fuzz_data = CreateFuzzData(data, size);
  auto new_trace_session =
      perfetto::Tracing::NewTrace(perfetto::kInProcessBackend);

  perfetto::TraceConfig cfg =
      CreateTrackEventTraceConfig(fuzz_data.cat, fuzz_data.buffer_in_mb);
  new_trace_session->Setup(cfg);
  new_trace_session->StartBlocking();
  for (int32_t i = 0; i < fuzz_data.num_track_events; ++i) {
    perfetto::TrackEvent::Begin(fuzz_data.cat.c_str(), fuzz_data.name.c_str());
  }
  for (int32_t i = 0; i < fuzz_data.num_track_events; ++i) {
    perfetto::TrackEvent::End(fuzz_data.cat.c_str());
  }
  new_trace_session->StopBlocking();
  return ValidateRawTrace(new_trace_session->ReadTraceBlocking(),
                          fuzz_data.num_track_events);
}
}  // namespace
}  // namespace track_event_fuzz
}  // namespace perfetto

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  return perfetto::track_event_fuzz::FuzzTrackEvent(data, size);
}
