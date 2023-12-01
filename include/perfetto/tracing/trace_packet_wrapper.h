#ifndef INCLUDE_PERFETTO_TRACING_TRACE_PACKET_WRAPPER_H_
#define INCLUDE_PERFETTO_TRACING_TRACE_PACKET_WRAPPER_H_

#include "perfetto/protozero/message_handle.h"
#include "perfetto/tracing/trace_writer_base.h"

#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {

// RAII Wrapper for a trace packet that calls TraceWriterBase::FinishTracePacket
// on destruction. This makes sure that the emitted trace packet is immediately
// visible by the tracing service (during scraping).
class TracePacketWrapper {
 public:
  TracePacketWrapper() = default;
  explicit TracePacketWrapper(TraceWriterBase* trace_writer)
      : handle_(trace_writer->NewTracePacket()), trace_writer_(trace_writer) {}

  ~TracePacketWrapper() {
    if (handle_) {
      handle_->Finalize();
    }
    if (trace_writer_) {
      trace_writer_->FinishTracePacket();
    }
  }

  TracePacketWrapper(TracePacketWrapper&& handle) noexcept {
    *this = std::move(handle);
  }

  TracePacketWrapper& operator=(TracePacketWrapper&& other) noexcept {
    handle_ = std::move(other.handle_);
    if (trace_writer_) {
      trace_writer_->FinishTracePacket();
    }
    trace_writer_ = other.trace_writer_;
    other.trace_writer_ = nullptr;
    return *this;
  }

  explicit operator bool() const { return static_cast<bool>(handle_); }
  perfetto::protos::pbzero::TracePacket& operator*() const { return *handle_; }
  perfetto::protos::pbzero::TracePacket* operator->() const {
    return handle_.get();
  }
  perfetto::protos::pbzero::TracePacket* get() const { return handle_.get(); }

 private:
  protozero::MessageHandle<::perfetto::protos::pbzero::TracePacket> handle_;
  TraceWriterBase* trace_writer_ = nullptr;
};

static inline TracePacketWrapper NewTracePacketWrapper(
    TraceWriterBase* trace_writer) {
  return TracePacketWrapper(trace_writer);
}

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACE_PACKET_WRAPPER_H_
