#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <thread>

#include "perfetto/tracing/tracing.h"
#include "perfetto/tracing/track_event.h"
#include "protos/perfetto/config/data_source_config.gen.h"
#include "protos/perfetto/config/trace_config.gen.h"
#include "protos/perfetto/trace/trace.pb.h"

namespace perfetto {
namespace track_event_fuzz {
namespace {

// Categories need to be compile time constants.
constexpr char cat1[] = "cat1";
constexpr char cat2[] = "cat2";
constexpr char cat3[] = "cat3";
constexpr uint8_t kMaxCategories = 3;

// These maximum values are choosen so that we exercise a reasonable amount of
// the code, but we don't take to long on a single fuzzer input.
constexpr uint8_t kMaxSessions = 6;
constexpr uint8_t kMaxBufferSizeInMB = 255;
constexpr uint8_t kMaxEventNames = 50;
constexpr uint8_t kMaxThreads = 4;

// See CreateFuzzData for the data we create out of the provided input.
constexpr size_t kMinSizeInBytes =
    // Number of tracing sessions to do (module max above).
    1 +
    // Size of the buffer in MBs (module max above).
    1 +
    // The number of categories to use (module max above).
    1 +
    // The number of threads to emit events.
    1 +
    // Number of track events to emit. Limited to 255 by the 1 byte size. Could
    // be zero.
    1 +
    // The number of event names (module max above) we should aim to output.
    // Each name will be roughly the same size, but the last one (when we've
    // consumed the remaining input data) will be whatever is left.
    1 +
    // There has to be enough data to make at least one name of length 1.
    1;

// Convenience struct that holds all the variables needed to run our test which
// we've extracted out of the provided random data.
struct FuzzData {
  uint8_t num_track_events = 0;
  uint8_t buffer_size_in_mb = 0;
  uint8_t num_threads = 0;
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

// This goes through and extracts information from the random |data| which is
// fuzzer provided. If you extract a new byte consider updating kMinSizeInBytes
// above.
FuzzData CreateFuzzData(const uint8_t* data, size_t size) {
  PERFETTO_CHECK(size >= kMinSizeInBytes);
  FuzzData result;
  size_t idx = 0;
  // Consume one byte and choose the number of categories to include. We have
  // kMaxCategories static categories. FALLTHROUGH intended.
  uint8_t num_categories = (data[idx++] % kMaxCategories) + 1;
  if (num_categories >= 1) {
    result.categories.push_back(cat1);
  }
  if (num_categories >= 2) {
    result.categories.push_back(cat2);
  }
  if (num_categories >= 3) {
    result.categories.push_back(cat3);
  }
  PERFETTO_CHECK(num_categories <= 3);
  // Consume one byte to determine how threads to emit on. This could be zero
  // (the main thread will always emit events).
  result.num_threads = data[idx++] % kMaxThreads;
  // Consume one byte for the number of tracing sessions we should do. Will
  // always be at least 1.
  result.num_tracing_sessions = data[idx++] % kMaxSessions + 1;
  // Consume one byte to set the buffer size. Will always be at least 1 MB.
  result.buffer_size_in_mb = data[idx++] % kMaxBufferSizeInMB + 1;
  // Consume one byte to decide how many track events to emit. (We might emit
  // zero).
  result.num_track_events = data[idx++];
  // Divide the remaining size into |num_track_events| equal parts (if there is
  // any remainder we give it to the last name). We need any resulting string to
  // be at least 1 char each so at minimum we consume 1 bytes here (if input is
  // kMinSizeInBytes).
  uint8_t num_event_names = data[idx++] % kMaxEventNames + 1;
  size_t string_length = (size - idx) / num_event_names;
  for (uint8_t i = 0; i < num_event_names; ++i) {
    if (idx + string_length > size || string_length == 0) {
      // If we can't generate a string of string_length (or string_length is
      // zero) but we have some data left generate a single name that uses the
      // remaining data.
      //
      // Notes string_length == zero can happen if num_event_names is large (say
      // 50) and the remaining data is less then that (say 40). Then we'd have
      // 40 / 50 which in integer division is 0.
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

// This ensures that at the end of a tracing session we get something reasonable
// back.
//
// TODO(nuskos): currently this function performs the minimum amount of
// verification (just ensuring we saw all the packets we expected). We should
// consider validating other things about TrackEvents (thread descriptors,
// interned state, etc).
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

// Initialize the perfetto client API in process. Should only be called once.
bool InitializeInProcessTracing() {
  perfetto::TracingInitArgs args;
  args.backends |= perfetto::BackendType::kInProcessBackend;
  perfetto::Tracing::Initialize(args);
  perfetto::TrackEvent::Initialize();
  return true;
}

// Returns the trace config that activates the given |categories| and has
// |buffer_in_mb| as the total buffer size.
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

uint64_t EmitTrackEvents(const FuzzData& fuzz_data) {
  uint64_t emitted_events = 0;
  for (const char* cat : fuzz_data.categories) {
    for (const std::string& name : fuzz_data.event_names) {
      for (uint32_t i = 0; i < fuzz_data.num_track_events; ++i) {
        ++emitted_events;
        perfetto::TrackEvent::Begin(cat, name.c_str());
      }
      for (uint32_t i = 0; i < fuzz_data.num_track_events; ++i) {
        ++emitted_events;
        perfetto::TrackEvent::End(cat);
      }
    }
  }
  perfetto::TrackEvent::Flush();
  return emitted_events;
}

int FuzzTrackEvent(const uint8_t* data, size_t size) {
  // If we don't have enough data to generate a reasonable test quickly skip
  // this input.
  if (size < kMinSizeInBytes) {
    return 0;
  }
  // static to ensure we only initialize this once.
  static bool inited = InitializeInProcessTracing();
  PERFETTO_CHECK(inited);

  // Gather all the fuzz data from the provided random |data|.
  const FuzzData fuzz_data = CreateFuzzData(data, size);
  PERFETTO_DLOG("Running fuzz with %" PRIu32 " sessions, %" PRIu64
                " threads, %" PRIu64 " categories, %" PRIu64
                " unique names, and 2 (Begin/End) * %" PRIu32 " events.",
                fuzz_data.num_tracing_sessions, fuzz_data.num_threads + 1,
                fuzz_data.categories.size(), fuzz_data.event_names.size(),
                fuzz_data.num_track_events);

  // Now create the config and run the configured fuzzes on each thread plus
  // this one.
  std::vector<std::unique_ptr<perfetto::TracingSession>> sessions;
  const perfetto::TraceConfig cfg = CreateTrackEventTraceConfig(
      fuzz_data.categories, fuzz_data.buffer_size_in_mb);
  for (uint8_t i = 0; i < fuzz_data.num_tracing_sessions; ++i) {
    sessions.push_back(
        perfetto::Tracing::NewTrace(perfetto::kInProcessBackend));
    sessions.back()->Setup(cfg);
    sessions.back()->Start();
  }
  // Now ensure they are all started before we write any events.
  for (auto& session : sessions) {
    session->StartBlocking();
  }
  // Setup each thread to EmitTrackEvents.
  std::vector<std::thread> threads;
  for (uint8_t i = 0; i < fuzz_data.num_threads; ++i) {
    threads.emplace_back(&EmitTrackEvents, fuzz_data);
  }
  // This will generate TrackEvents based on |fuzz_data| on the main thread.
  uint64_t expected_events = EmitTrackEvents(fuzz_data);

  // Wait for all threads to finish.
  for (auto& thread : threads) {
    thread.join();
  }
  // Stop (first concurrently then blocking) and validate the resulting trace.
  //
  // TODO(nuskos): Ask Sami about this. I would naively think this would work,
  // (like it does above with Start() & StartBlocking(), but calling
  // StopBlocking() if you've already stopped the tracing session causes your
  // program to hang (because it can never stop?). This is because the tracing
  // config given in Setup gets reset() which causes it to early out with the
  // error "Must call Setup(config) first".
  // for (auto& session : sessions) {
  //  session->Stop();
  // }
  for (auto& session : sessions) {
    session->StopBlocking();
    int result =
        ValidateRawTrace(session->ReadTraceBlocking(),
                         expected_events * (fuzz_data.num_threads + 1));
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
