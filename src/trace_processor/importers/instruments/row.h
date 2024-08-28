#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_INSTRUMENTS_ROW_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_INSTRUMENTS_ROW_H_

#include <cstdint>
#include <string>
#include <vector>

namespace perfetto::trace_processor::instruments_importer {

struct Binary {
  std::string path;
  std::string uuid;
  long long load_addr = 0;
  long long max_addr = 0;
};

struct Frame {
  long long addr = 0;
  std::shared_ptr<Binary> binary;
};

struct Process {
  int pid = 0;
  std::string fmt;
};

struct Thread {
  int tid = 0;
  std::string fmt;
  std::shared_ptr<Process> process;
};

struct Row {
  int64_t sample_time;
  uint32_t core_id;
  std::shared_ptr<Thread> thread;
  std::shared_ptr<std::vector<std::shared_ptr<Frame>>> backtrace;
};

}  // namespace perfetto::trace_processor::instruments_importer

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_INSTRUMENTS_ROW_H_
