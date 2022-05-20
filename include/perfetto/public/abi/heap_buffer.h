#ifndef INCLUDE_PERFETTO_PUBLIC_ABI_HEAP_BUFFER_H_
#define INCLUDE_PERFETTO_PUBLIC_ABI_HEAP_BUFFER_H_

#include "perfetto/public/abi/stream_writer_abi.h"
#include "perfetto/public/protozero_message.h"

#ifdef __cplusplus
extern "C" {
#endif

struct PerfettoHeapBuffer;

struct PerfettoHeapBuffer* PERFETTO_SDK_EXPORT
perfetto_heap_buffer_create(struct PerfettoStreamWriter*);

void PERFETTO_SDK_EXPORT
perfetto_heap_buffer_copy_content(struct PerfettoHeapBuffer*,
                                  struct PerfettoStreamWriter*,
                                  void* dst,
                                  size_t);

void PERFETTO_SDK_EXPORT
perfetto_heap_buffer_destroy(struct PerfettoHeapBuffer*,
                             struct PerfettoStreamWriter*);

#ifdef __cplusplus
}
#endif

#endif  // INCLUDE_PERFETTO_PUBLIC_ABI_HEAP_BUFFER_H_
