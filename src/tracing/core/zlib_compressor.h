#ifndef SRC_TRACING_CORE_ZLIB_COMPRESSOR_H_
#define SRC_TRACING_CORE_ZLIB_COMPRESSOR_H_

#include <cstddef>
#include <memory>
#include <vector>

#include <zlib.h>

#include "perfetto/ext/tracing/core/slice.h"
#include "perfetto/ext/tracing/core/trace_packet.h"

namespace perfetto {

// A compressor for `TracePacket`s that uses zlib. The class is exposed for
// testing.
class ZlibCompressor {
 public:
  ZlibCompressor();
  ~ZlibCompressor();

  void PushPacket(const TracePacket& packet);

  size_t output_size() const { return total_new_slices_size_; }

  TracePacket Finish();

  // Matches TracingServiceImpl::kMaxTracePacketSliceSize
  static constexpr size_t kSliceSize = 128 * 1024 - 512;

 private:
  void PushData(const void* data, unsigned int size);
  void FlushOutput();

  z_stream stream_;
  size_t total_new_slices_size_ = 0;
  std::vector<Slice> new_slices_;
  std::unique_ptr<uint8_t[]> last_slice_;
};

void ZlibCompressFn(std::vector<TracePacket>*);

}  // namespace perfetto

#endif  // SRC_TRACING_CORE_ZLIB_COMPRESSOR_H_
