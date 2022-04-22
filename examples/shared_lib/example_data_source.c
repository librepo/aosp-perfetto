#include <string.h>
#include <unistd.h>

#include "perfetto/public/perfetto_c.h"

PERFETTO_DATA_SOURCE(custom);

int main() {
  perfetto_init(PERFETTO_BACKEND_SYSTEM);
  PERFETTO_DATA_SOURCE_REGISTER(custom, "com.example.custom_data_source");

  for (;;) {
    PERFETTO_DATA_SOURCE_TRACE(custom, ctx) {}
    sleep(1);
  }
}
