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

// These maximum values are chosen so that we exercise a reasonable amount of
// the code, but we don't take to long on a single fuzzer input.
constexpr uint8_t kMaxSessions = 5;
constexpr uint8_t kMaxBufferSizeInMB = 128;
constexpr uint8_t kMaxThreads = 4;
constexpr uint8_t kMaxTrackEvents = 128;
constexpr uint8_t kValidateTracePercent = 32;
constexpr uint8_t kMaxEventNames = 32;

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
    // One byte to determine if we should read back the trace and perform
    // validation (this requires blocking reads and slows down the fuzzer).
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
  bool validate_trace = false;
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
  result.num_track_events = data[idx++] % kMaxTrackEvents;
  // Consume one Byte to decide if we should validate the returned trace. This
  // is expressed using modulo so that <= X, means ~X percentage of time we will
  // validate the trace.
  result.validate_trace =
      (data[idx++] % 101) + 1 <= kValidateTracePercent ? true : false;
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
      // 50) and the remaining data is less than that (say 40). Then we'd have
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

struct TraceData {
  std::mutex mutex;
  std::vector<char> trace;
  bool is_finished;
  std::condition_variable notify_finished;
};

struct SessionData {
  std::unique_ptr<perfetto::TracingSession> session;
  std::unique_ptr<TraceData> data;
};

class SessionManager {
 public:
  static SessionManager StartSessions(const FuzzData* const fuzz_data) {
    SessionManager manager(fuzz_data);
    return manager;
  }

  SessionManager(const FuzzData* const fuzz_data) : fuzz_data_(fuzz_data) {
    PERFETTO_CHECK(fuzz_data);
    const perfetto::TraceConfig cfg = CreateTrackEventTraceConfig(
        fuzz_data->categories, fuzz_data->buffer_size_in_mb);
    for (uint8_t i = 0; i < fuzz_data->num_tracing_sessions; ++i) {
      sessions_.push_back(
          {perfetto::Tracing::NewTrace(perfetto::kInProcessBackend),
           std::unique_ptr<TraceData>(new TraceData{})});
      sessions_.back().session->Setup(cfg);
      sessions_.back().session->Start();
    }
    // If we aren't validating the received traces then we can just early out
    // and save ourselves a blocking start (and test the async path).
    if (!fuzz_data_->validate_trace) {
      return;
    }
    // Since we are validating we need to ensure the trace is fully started
    // before we emit any events or spin up any threads to ensure we don't drop
    // data.
    for (auto& session : sessions_) {
      session.session->StartBlocking();
    }
  }

  void EmitEventsPerThread() {
    // Setup each thread to EmitTrackEvents now that the trace is fully
    // started.
    for (uint8_t i = 0; i < fuzz_data_->num_threads; ++i) {
      threads_.emplace_back(&EmitTrackEvents, *fuzz_data_);
    }
    // This will generate TrackEvents on the main thread.
    auto num_events = EmitTrackEvents(*fuzz_data_);

    for (auto& session : sessions_) {
      auto* trace_data = session.data.get();

      if (fuzz_data_->validate_trace) {
        session.session->ReadTrace(
            [trace_data](perfetto::TracingSession::ReadTraceCallbackArgs cb) {
              auto& vec = trace_data->trace;
              vec.insert(vec.end(), cb.data, cb.data + cb.size);
            });
      }
    }
    expected_events_ = num_events * (fuzz_data_->num_threads + 1);
  }

  void StopTracesAsync() {
    // Wait for all threads to finish and then stop all the traces.
    for (auto& thread : threads_) {
      thread.join();
    }

    for (auto& session : sessions_) {
      session.session->Stop();
      if (fuzz_data_->validate_trace) {
        // Read any remaining data and when finished notify the main thread that
        // it can then validate the trace.
        auto* trace_data = session.data.get();
        session.session->ReadTrace(
            [trace_data](perfetto::TracingSession::ReadTraceCallbackArgs cb) {
              auto& vec = trace_data->trace;
              vec.insert(vec.end(), cb.data, cb.data + cb.size);
              std::unique_lock<std::mutex> lock(trace_data->mutex);
              trace_data->is_finished = !cb.has_more;
              if (trace_data->is_finished) {
                trace_data->notify_finished.notify_one();
              }
            });
      }
    }
  }

  int ValidateTracesBlocking() {
    for (auto& session : sessions_) {
      session.session->StopBlocking();
      // Wait until we've got all the data from all the sessions and threads
      // and perform validation.
      std::unique_lock<std::mutex> lock(session.data->mutex);
      session.data->notify_finished.wait(
          lock, [&] { return session.data->is_finished; });
      std::vector<char> final_read = session.session->ReadTraceBlocking();
      session.data->trace.insert(session.data->trace.end(), final_read.begin(),
                                 final_read.end());
      int value = ValidateRawTrace(session.data->trace, expected_events_);
      if (value != 0) {
        return value;
      }
    }
    return 0;
  }

 private:
  std::vector<SessionData> sessions_;
  std::vector<std::thread> threads_;
  const FuzzData* const fuzz_data_;
  uint64_t expected_events_ = 0;
};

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
  PERFETTO_DLOG("Running fuzz with %" PRIu32 " sessions, %" PRIu32
                " threads, %" PRIu64 " categories, %" PRIu64
                " unique names, and 2 (Begin/End) * %" PRIu32 " events.",
                fuzz_data.num_tracing_sessions, fuzz_data.num_threads + 1,
                fuzz_data.categories.size(), fuzz_data.event_names.size(),
                fuzz_data.num_track_events);

  SessionManager manager = SessionManager::StartSessions(&fuzz_data);
  manager.EmitEventsPerThread();
  manager.StopTracesAsync();
  // In the past some issues have been hidden due to the blocking nature of
  // waiting for the trace to fully end so we support the fuzzer both validating
  // and not validating traces.
  if (fuzz_data.validate_trace) {
    PERFETTO_CHECK(manager.ValidateTracesBlocking() == 0);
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
