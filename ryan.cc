
#include "perfetto/profiling/pprof_builder.h"

int main() {
  perfetto::trace_to_text::TraceToPprof(nullptr, nullptr);
  return 0;
}
