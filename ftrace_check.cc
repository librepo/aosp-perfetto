#include <fcntl.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include <cinttypes>
#include <string>

#include "perfetto/base/logging.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/getopt.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_splitter.h"

#include "src/traced/probes/ftrace/cpu_reader.h"

namespace perfetto {
namespace {

// stdin format:
// 3F AE 10 B5 E8 01 00 00 F0 0F 00 00 00 00 00 00   ?...............
// 03 00 00 00 F0 02 00 00 66 0D 00 00 01 07 15 00   ........f.......
// ...

int Main(int argc, char** argv) {
  std::string input;
  PERFETTO_CHECK(base::ReadFile("/dev/stdin", &input));

  char page[4096] = {0};
  char* wr = page;
  base::StringSplitter ss(std::move(input), '\n');
  while (ss.Next()) {
    PERFETTO_CHECK(ss.cur_token_size() > 48);
    char* rd = ss.cur_token();
    for (int i = 0; i < 16; i++) {
      PERFETTO_CHECK(sscanf(rd, "%2hhx", wr) == 1);
      rd += 3;
      wr++;
    }
  }

  // page filled
  uint8_t* p = reinterpret_cast<uint8_t*>(&page[0]);
  PERFETTO_CHECK(CpuReader::ValidateEventBounds(p));

  return 0;
}

}  // namespace
}  // namespace perfetto

int main(int argc, char** argv) {
  return perfetto::Main(argc, argv);
}
