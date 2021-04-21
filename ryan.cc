
#include "perfetto/profiling/pprof_builder.h"
#include "perfetto/trace_processor/trace_processor.h"

int main() {
  perfetto::trace_processor::Config cfg;
  perfetto::trace_processor::TraceProcessor::CreateInstance(cfg);
  perfetto::trace_to_text::TraceToPprof(nullptr, nullptr);
  return 0;
}
