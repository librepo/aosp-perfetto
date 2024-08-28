#include "src/trace_processor/importers/instruments/instruments_xml_tokenizer.h"

#include <map>

#include <expat.h>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/hash.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/public/fnv1a.h"
#include "protos/perfetto/trace/clock_snapshot.pbzero.h"
#include "src/trace_processor/importers/common/clock_tracker.h"
#include "src/trace_processor/importers/common/stack_profile_tracker.h"
#include "src/trace_processor/importers/instruments/row.h"
#include "src/trace_processor/sorter/trace_sorter.h"

namespace perfetto::trace_processor::instruments_importer {

namespace {

std::string MakeTrimmed(const char* chars, int len) {
  while (len > 0 && std::isspace(*chars)) {
    chars++;
    len--;
  }
  while (len > 0 && std::isspace(chars[len - 1])) {
    len--;
  }
  return std::string(chars, static_cast<size_t>(len));
}

}  // namespace

class InstrumentsXmlTokenizer::Impl {
 public:
  explicit Impl(TraceProcessorContext* context) : context_(context) {
    parser_ = XML_ParserCreate(nullptr);
    XML_SetElementHandler(parser_, ElementStart, ElementEnd);
    XML_SetCharacterDataHandler(parser_, CharacterData);
    XML_SetUserData(parser_, this);

    const char* subsystem = "dev.perfetto.instruments_clock";
    clock_ = static_cast<ClockTracker::ClockId>(
        PerfettoFnv1a(subsystem, strlen(subsystem)) | 0x80000000);
  }
  ~Impl() { XML_ParserFree(parser_); }

  base::Status Parse(TraceBlobView view) {
    if (!XML_Parse(parser_, reinterpret_cast<const char*>(view.data()),
                   static_cast<int>(view.length()), false)) {
      return base::ErrStatus("XML parse error at line %lu: %s\n",
                             XML_GetCurrentLineNumber(parser_),
                             XML_ErrorString(XML_GetErrorCode(parser_)));
    }
    return base::OkStatus();
  }

  base::Status End() {
    if (!XML_Parse(parser_, nullptr, 0, true)) {
      return base::ErrStatus("XML parse error at end, line %lu: %s\n",
                             XML_GetCurrentLineNumber(parser_),
                             XML_ErrorString(XML_GetErrorCode(parser_)));
    }
    return base::OkStatus();
  }

 private:
  static void ElementStart(void* data, const char* el, const char** attr) {
    reinterpret_cast<Impl*>(data)->ElementStart(el, attr);
  }
  static void ElementEnd(void* data, const char* el) {
    reinterpret_cast<Impl*>(data)->ElementEnd(el);
  }
  static void CharacterData(void* data, const char* chars, int len) {
    reinterpret_cast<Impl*>(data)->CharacterData(chars, len);
  }

  void ElementStart(const char* el, const char** attrs) {
    tag_stack_.emplace_back(el);
    std::string_view tag_name = tag_stack_.back();
    // for (const std::string& tag : tag_stack_) {
    //   printf("%s ", tag.c_str());
    // }
    // printf("\n");

    if (tag_name == "row") {
      current_row_ = Row{};
    } else if (tag_name == "thread") {
      MaybeCachedRef<std::shared_ptr<Thread>> thread_lookup =
          GetOrInsertByRef(attrs, thread_ref_to_thread_);
      if (thread_lookup.is_new) {
        thread_lookup.ref = std::make_shared<Thread>();

        for (int i = 2; attrs[i]; i += 2) {
          std::string key(attrs[i]);
          if (key == "fmt") {
            thread_lookup.ref->fmt = std::string(attrs[i + 1]);
          }
        }

        current_new_thread_ = thread_lookup.ref.get();
      }
      current_row_.thread = thread_lookup.ref;
    } else if (tag_name == "process") {
      MaybeCachedRef<std::shared_ptr<Process>> process_lookup =
          GetOrInsertByRef(attrs, process_ref_to_process_);
      if (process_lookup.is_new) {
        // Can only be processing a new process when processing a new thread.
        PERFETTO_DCHECK(current_new_thread_ != nullptr);

        process_lookup.ref = std::make_shared<Process>();

        for (int i = 2; attrs[i]; i += 2) {
          std::string key(attrs[i]);
          if (key == "fmt") {
            process_lookup.ref->fmt = std::string(attrs[i + 1]);
          }
        }

        current_new_process_ = process_lookup.ref.get();
      }
      if (current_new_thread_) {
        current_new_thread_->process = process_lookup.ref;
      }
    } else if (tag_name == "core") {
      MaybeCachedRef<uint32_t> core_id_lookup =
          GetOrInsertByRef(attrs, core_ref_to_core_);
      if (core_id_lookup.is_new) {
        current_new_core_id_ = &core_id_lookup.ref;
      } else {
        current_row_.core_id = core_id_lookup.ref;
      }
    } else if (tag_name == "sample-time") {
      MaybeCachedRef<int64_t> time_lookup =
          GetOrInsertByRef(attrs, sample_time_ref_to_time_);
      if (time_lookup.is_new) {
        current_sample_time_ref_ = &time_lookup.ref;
      } else {
        current_row_.sample_time = time_lookup.ref;
      }
    } else if (tag_name == "event-time") {
      // Reuse sample time ref for event times
      MaybeCachedRef<int64_t> time_lookup =
          GetOrInsertByRef(attrs, sample_time_ref_to_time_);
      if (time_lookup.is_new) {
        current_sample_time_ref_ = &time_lookup.ref;
      } else {
        current_row_.sample_time = time_lookup.ref;
      }
    } else if (tag_name == "subsystem") {
      MaybeCachedRef<std::string> subsystem_lookup =
          GetOrInsertByRef(attrs, subsystem_ref_to_subsystem_);
      current_subsystem_ref_ = &subsystem_lookup.ref;
    } else if (tag_name == "uint64") {
      // The only uint64 we care about is the one for the clock sync, which is
      // expected to contain exactly one uint64 value -- we'll
      // map all uint64 to a single value and check against the subsystem
      // when the row is closed.
      MaybeCachedRef<uint64_t> uint64_lookup =
          GetOrInsertByRef(attrs, os_log_metadata_or_uint64_ref_to_uint64_);
      if (uint64_lookup.is_new) {
        current_uint64_ref_ = &uint64_lookup.ref;
      } else {
        if (current_os_log_metadata_uint64_ref_) {
          // Update the os-log-metadata's uint64 value with this uint64 value.
          *current_os_log_metadata_uint64_ref_ = uint64_lookup.ref;
        }
      }
    } else if (tag_name == "os-log-metadata") {
      // The only os-log-metadata we care about is the one with the single
      // uint64 clock sync value, so also map this to uint64 values with its own
      // id.
      MaybeCachedRef<uint64_t> uint64_lookup =
          GetOrInsertByRef(attrs, os_log_metadata_or_uint64_ref_to_uint64_);
      current_os_log_metadata_uint64_ref_ = &uint64_lookup.ref;
    } else if (tag_name == "backtrace") {
      MaybeCachedRef<std::shared_ptr<std::vector<std::shared_ptr<Frame>>>>
          backtrace_lookup =
              GetOrInsertByRef(attrs, backtrace_ref_to_backtrace_);
      if (backtrace_lookup.is_new) {
        backtrace_lookup.ref =
            std::make_shared<std::vector<std::shared_ptr<Frame>>>();
      }
      current_row_.backtrace = backtrace_lookup.ref;
    } else if (tag_name == "frame") {
      MaybeCachedRef<std::shared_ptr<Frame>> frame_lookup =
          GetOrInsertByRef(attrs, frame_ref_to_frame_);
      if (frame_lookup.is_new) {
        frame_lookup.ref = std::make_shared<Frame>();
        for (int i = 2; attrs[i]; i += 2) {
          std::string key(attrs[i]);
          if (key == "addr") {
            frame_lookup.ref->addr = strtoll(attrs[i + 1], nullptr, 16);
          }
        }
        current_new_frame_ = frame_lookup.ref.get();
      }
      current_row_.backtrace->push_back(frame_lookup.ref);
    } else if (tag_name == "binary") {
      // Can only be processing a binary when processing a new frame.
      PERFETTO_DCHECK(current_new_frame_ != nullptr);

      MaybeCachedRef<std::shared_ptr<Binary>> binary_lookup =
          GetOrInsertByRef(attrs, binary_ref_to_binary_);
      if (binary_lookup.is_new) {
        binary_lookup.ref = std::make_shared<Binary>();
        for (int i = 2; attrs[i]; i += 2) {
          std::string key(attrs[i]);
          if (key == "path") {
            binary_lookup.ref->path = std::string(attrs[i + 1]);
          } else if (key == "UUID") {
            binary_lookup.ref->uuid = std::string(attrs[i + 1]);
          } else if (key == "load-addr") {
            binary_lookup.ref->load_addr = strtoll(attrs[i + 1], nullptr, 16);
          }
        }
        binary_lookup.ref->max_addr = binary_lookup.ref->load_addr;
      }
      PERFETTO_DCHECK(current_row_.backtrace->back()->binary == nullptr);
      current_new_frame_->binary = binary_lookup.ref;
    }
  }

  void ElementEnd(const char* el) {
    PERFETTO_DCHECK(el == tag_stack_.back());
    std::string tag_name = std::move(tag_stack_.back());
    tag_stack_.pop_back();

    if (tag_name == "row") {
      if (current_row_.backtrace) {
        base::StatusOr<int64_t> trace_ts =
            ToTraceTimestamp(current_row_.sample_time);
        if (!trace_ts.ok()) {
          PERFETTO_DLOG("Skipping timestamp %ld, no clock snapshot yet",
                        current_row_.sample_time);
        } else {
          context_->sorter->PushInstrumentsRow(*trace_ts,
                                               std::move(current_row_));
        }
      } else if (current_subsystem_ref_ != nullptr) {
        if (*current_subsystem_ref_ == "dev.perfetto.clock_sync") {
          PERFETTO_DCHECK(current_os_log_metadata_uint64_ref_ != nullptr);
          uint64_t clock_sync_timestamp = *current_os_log_metadata_uint64_ref_;
          if (latest_clock_sync_timestamp_ > clock_sync_timestamp) {
            PERFETTO_DLOG("Skipping timestamp %ld, non-monotonic sync deteced",
                          current_row_.sample_time);
          } else {
            latest_clock_sync_timestamp_ = clock_sync_timestamp;
            auto status = context_->clock_tracker->AddSnapshot(
                {{clock_, current_row_.sample_time},
                 {protos::pbzero::ClockSnapshot::Clock::BOOTTIME,
                  static_cast<int64_t>(latest_clock_sync_timestamp_)}});
            if (!status.ok()) {
              PERFETTO_FATAL("Error adding clock snapshot: %s",
                             status.status().c_message());
            }
          }
        }
        current_subsystem_ref_ = nullptr;
        current_os_log_metadata_uint64_ref_ = nullptr;
        current_uint64_ref_ = nullptr;
      }
    } else if (current_new_frame_ != nullptr && tag_name == "frame") {
      if (current_new_frame_->binary) {
        // We don't know what the binary's mapping end is, but we know that the
        // current frame is inside of it, so use that.
        PERFETTO_DCHECK(current_new_frame_->addr >
                        current_new_frame_->binary->load_addr);
        if (current_new_frame_->addr > current_new_frame_->binary->max_addr) {
          current_new_frame_->binary->max_addr = current_new_frame_->addr;
        }
      }
      current_new_frame_ = nullptr;
    } else if (current_new_thread_ != nullptr && tag_name == "thread") {
      current_new_thread_ = nullptr;
    } else if (current_new_process_ != nullptr && tag_name == "process") {
      current_new_process_ = nullptr;
    } else if (current_new_core_id_ != nullptr && tag_name == "core") {
      current_new_core_id_ = nullptr;
    }
  }

  void CharacterData(const char* chars, int len) {
    std::string_view tag_name = tag_stack_.back();
    if (current_sample_time_ref_ != nullptr && tag_name == "sample-time") {
      std::string s = MakeTrimmed(chars, len);
      current_row_.sample_time = *current_sample_time_ref_ = stoll(s);
      current_sample_time_ref_ = nullptr;
    } else if (current_sample_time_ref_ != nullptr &&
               tag_name == "event-time") {
      std::string s = MakeTrimmed(chars, len);
      current_row_.sample_time = *current_sample_time_ref_ = stoll(s);
      current_sample_time_ref_ = nullptr;
    } else if (current_new_thread_ != nullptr && tag_name == "tid") {
      std::string s = MakeTrimmed(chars, len);
      current_new_thread_->tid = stoi(s);
    } else if (current_new_process_ != nullptr && tag_name == "pid") {
      std::string s = MakeTrimmed(chars, len);
      current_new_process_->pid = stoi(s);
    } else if (current_new_core_id_ != nullptr && tag_name == "core") {
      std::string s = MakeTrimmed(chars, len);
      *current_new_core_id_ = static_cast<uint32_t>(stoul(s));
    } else if (current_subsystem_ref_ != nullptr && tag_name == "subsystem") {
      std::string s = MakeTrimmed(chars, len);
      *current_subsystem_ref_ = s;
    } else if (current_uint64_ref_ != nullptr &&
               current_os_log_metadata_uint64_ref_ != nullptr &&
               tag_name == "uint64") {
      std::string s = MakeTrimmed(chars, len);
      *current_os_log_metadata_uint64_ref_ = *current_uint64_ref_ = stoull(s);
    }
  }

  base::StatusOr<int64_t> ToTraceTimestamp(int64_t time) {
    base::StatusOr<int64_t> trace_ts =
        context_->clock_tracker->ToTraceTime(clock_, time);

    if (PERFETTO_LIKELY(trace_ts.ok())) {
      latest_timestamp_ = std::max(latest_timestamp_, *trace_ts);
    }

    return trace_ts;
  }

  template <typename Value>
  struct MaybeCachedRef {
    Value& ref;
    bool is_new;
  };
  template <typename Value>
  MaybeCachedRef<Value> GetOrInsertByRef(const char** attrs,
                                         std::map<unsigned long, Value>& map) {
    PERFETTO_DCHECK(attrs[0] != nullptr);
    PERFETTO_DCHECK(attrs[1] != nullptr);
    std::string key(attrs[0]);
    PERFETTO_DCHECK(key == "ref" || key == "id");
    unsigned long id = strtoul(attrs[1], nullptr, 10);
    // printf("  id: %d\n", id);
    return {map[id], key == "id"};
  }

  TraceProcessorContext* context_;

  XML_Parser parser_;
  std::vector<std::string> tag_stack_;
  int64_t latest_timestamp_;

  // TODO(leszeks): Consider merging these into a single map from ID to
  // a variant (or similar).
  std::map<unsigned long, std::shared_ptr<Thread>> thread_ref_to_thread_;
  std::map<unsigned long, std::shared_ptr<Process>> process_ref_to_process_;
  std::map<unsigned long, uint32_t> core_ref_to_core_;
  std::map<unsigned long, int64_t> sample_time_ref_to_time_;
  std::map<unsigned long, std::shared_ptr<Binary>> binary_ref_to_binary_;
  std::map<unsigned long, std::shared_ptr<Frame>> frame_ref_to_frame_;
  std::map<unsigned long, std::shared_ptr<std::vector<std::shared_ptr<Frame>>>>
      backtrace_ref_to_backtrace_;
  std::map<unsigned long, std::string> subsystem_ref_to_subsystem_;
  std::map<unsigned long, uint64_t> os_log_metadata_or_uint64_ref_to_uint64_;

  Row current_row_;
  int64_t* current_sample_time_ref_ = nullptr;
  Thread* current_new_thread_ = nullptr;
  Process* current_new_process_ = nullptr;
  uint32_t* current_new_core_id_ = nullptr;
  Frame* current_new_frame_ = nullptr;

  ClockTracker::ClockId clock_;
  std::string* current_subsystem_ref_ = nullptr;
  uint64_t* current_os_log_metadata_uint64_ref_ = nullptr;
  uint64_t* current_uint64_ref_ = nullptr;
  uint64_t latest_clock_sync_timestamp_ = 0;
};

InstrumentsXmlTokenizer::InstrumentsXmlTokenizer(TraceProcessorContext* context)
    : impl_(new Impl(context)) {}
InstrumentsXmlTokenizer::~InstrumentsXmlTokenizer() {
  delete impl_;
}

base::Status InstrumentsXmlTokenizer::Parse(TraceBlobView view) {
  return impl_->Parse(std::move(view));
}

[[nodiscard]] base::Status InstrumentsXmlTokenizer::NotifyEndOfFile() {
  return impl_->End();
}

}  // namespace perfetto::trace_processor::instruments_importer
