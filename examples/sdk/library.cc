#include "trace_categories.h"

void __attribute__((visibility("default"))) LibraryFunc() {
  printf("Hello from the library\n");
  TRACE_EVENT("rendering", "LibraryFunc",
              [](perfetto::EventContext) { printf("Library is tracing\n"); });
}