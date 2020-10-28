#ifndef SRC_PROFILING_SYMBOLIZER_SUBPROCESS_H_
#define SRC_PROFILING_SYMBOLIZER_SUBPROCESS_H_

#include <string>
#include <vector>

#include "perfetto/ext/base/optional.h"
#if !PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
#include "perfetto/ext/base/pipe.h"
#endif

namespace perfetto {
namespace profiling {

class Subprocess {
 public:
  Subprocess(const std::string& file, std::vector<std::string> args);

  virtual ~Subprocess();
  virtual long Write(const char* buffer, size_t size);
  virtual long Read(char* buffer, size_t size);
private:
#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
  void* child_pipe_in_read_ = nullptr;
  void* child_pipe_in_write_ = nullptr;
  void* child_pipe_out_read_ = nullptr;
  void* child_pipe_out_write_ = nullptr;
#else
  base::Pipe input_pipe_;
  base::Pipe output_pipe_;

  pid_t pid_ = -1;
#endif
};

}  // namespace profiling
}  // namespace perfetto

#endif  // SRC_PROFILING_SYMBOLIZER_SUBPROCESS_H_
