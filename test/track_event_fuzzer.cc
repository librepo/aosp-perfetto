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

constexpr char cat1[] = "cat1";
constexpr char cat2[] = "cat2";
constexpr char cat3[] = "cat3";

// See CreateFuzzData for the data we create out of the provided input.
constexpr size_t kMinSizeInBytes =
    // Number of track events to emit (max is 256).
    1 +
    // Size of the buffer in MBs (max is 256 MB).
    1 +
    // Number of tracing sessions to do (modulo 5).
    1 +
    // The number of categories to use (we take the byte and mod by 3 and add
    // 1).
    1 +
    // The number of event names (module 10) we should aim to output. Each name
    // will be roughly the same size, but the last one (when we've consumed the
    // remaining input data) will be whatever is left.
    1 +
    // There has to be enough data to make at least one name of length 1.
    1;

struct FuzzData {
  uint8_t num_track_events = 0;
  uint8_t buffer_in_mb = 0;
  uint8_t num_tracing_sessions = 0;
  std::vector<const char*> categories = {};
  std::vector<std::string> event_names = {};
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
  // Consume one byte to decide how many track events to emit. This is limited
  // to 256 just to ensure the fuzzer moves at a reasonable pace.
  result.num_track_events = data[idx++];
  // Consume one byte to set the buffer size (maximum of 256 MB buffer). Also if
  // this byte happens to be zero we need some space at minimum so assign a 1 MB
  // buffer.
  result.buffer_in_mb = data[idx++];
  if (result.buffer_in_mb == 0) {
    result.buffer_in_mb = 1;
  }
  // Consume one byte for the number of tracing sessions we should do. Will
  // always be at least 1, but maximum of 3.
  result.num_tracing_sessions = data[idx++] % 3 + 1;
  // Consume one byte and choose the number of categories to include. We have 3
  // static categories so we modulo by 3 and add one to get our count.
  uint8_t num_categories = (data[idx++] % 3) + 1;
  switch (num_categories) {
    case 3:
      result.categories.push_back(cat3);
    case 2:
      result.categories.push_back(cat2);
    case 1:
      result.categories.push_back(cat1);
      break;
  }

  // Divide the remaining size into two equal parts (if any remainder we give it
  // to name for no real reason). We need the resulting string to be at least 1
  // char each so at minimum we consume 2 bytes here (if input is
  // kMinSizeInBytes).
  uint8_t num_event_names = data[idx++] % 10 + 1;
  size_t string_length = (size - idx) / num_event_names;
  for (uint8_t i = 0; i < num_event_names; ++i) {
    if (idx + string_length > size) {
      // If we can't generate a string of string_length but we have some data
      // left generate a name that is uses the remaining data.
      if (idx < size) {
        result.event_names.push_back(MakeString(&data[idx], size - idx));
        idx = size;
        break;
      }
    }
    result.event_names.push_back(MakeString(&data[idx], string_length));
    idx += string_length;
  }
  return result;
}

int ValidateRawTrace(const std::vector<char>& raw_trace,
                     uint64_t expected_events) {
  perfetto::protos::Trace trace;
  if (!trace.ParseFromArray(raw_trace.data(), int(raw_trace.size()))) {
    return 2;
  }
  uint64_t total = 0;
  for (const auto& packet : trace.packet()) {
    if (packet.has_track_event()) {
      ++total;
    }
  }
  if (expected_events != total) {
    PERFETTO_DLOG("Received %" PRIu64 " but expected %" PRIu64 " track events.",
                  total, expected_events);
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

perfetto::TraceConfig CreateTrackEventTraceConfig(
    std::vector<const char*> categories,
    uint8_t buffer_in_mb) {
  perfetto::TraceConfig cfg;
  cfg.add_buffers()->set_size_kb(1024 * buffer_in_mb);
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name("track_event");
  // TODO(nuskos): support multiple categories (with different target buffers?).
  ds_cfg->set_legacy_config(categories[0]);
  ds_cfg->set_target_buffer(0);
  return cfg;
}

int FuzzTrackEvent(const uint8_t* data, size_t size) {
  if (size < kMinSizeInBytes) {
    return 0;
  }
  static bool inited = InitializeInProcessTracing();
  if (!inited) {
    return 7;
  }
  const std::vector<const char*> categories = {cat1, cat2, cat3};
  const FuzzData fuzz_data = CreateFuzzData(data, size);
  const perfetto::TraceConfig cfg =
      CreateTrackEventTraceConfig(fuzz_data.categories, fuzz_data.buffer_in_mb);
  PERFETTO_DLOG("Running %" PRIu32 " sessions with  %" PRIu64
                " categories, and %" PRIu64 " events names and 2 * %" PRIu32
                " events.",
                fuzz_data.num_tracing_sessions, fuzz_data.categories.size(),
                fuzz_data.event_names.size(), fuzz_data.num_track_events);
  for (uint8_t sessions = 0; sessions < fuzz_data.num_tracing_sessions;
       ++sessions) {
    auto new_trace_session =
        perfetto::Tracing::NewTrace(perfetto::kInProcessBackend);
    new_trace_session->Setup(cfg);
    new_trace_session->StartBlocking();
    for (const char* cat : fuzz_data.categories) {
      for (const std::string& name : fuzz_data.event_names) {
        for (uint32_t i = 0; i < fuzz_data.num_track_events; ++i) {
          perfetto::TrackEvent::Begin(cat, name.c_str());
        }
        for (uint32_t i = 0; i < fuzz_data.num_track_events; ++i) {
          perfetto::TrackEvent::End(cat);
        }
      }
    }
    // Flush to ensure that all data get written.
    perfetto::TrackEvent::Flush();
    new_trace_session->StopBlocking();
    uint64_t expected_events = fuzz_data.num_track_events * 2 *
                               fuzz_data.event_names.size() *
                               fuzz_data.categories.size();
    int result = ValidateRawTrace(new_trace_session->ReadTraceBlocking(),
                                  expected_events);
    if (result != 0) {
      return result;
    }
  }
  return 0;
}
}  // namespace
}  // namespace track_event_fuzz
}  // namespace perfetto

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  return perfetto::track_event_fuzz::FuzzTrackEvent(data, size);
}
