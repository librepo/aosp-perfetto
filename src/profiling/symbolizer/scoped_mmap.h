#ifndef SRC_PROFILING_SYMBOLIZER_SCOPED_MMAP_H_
#define SRC_PROFILING_SYMBOLIZER_SCOPED_MMAP_H_

#include "perfetto/ext/base/optional.h"

namespace perfetto {
namespace profiling {

class ScopedMmap {
 public:
  ScopedMmap(const char* fname,
             void* addr,
             size_t length,
             int prot,
             int flags,
             off_t offset);
  virtual ~ScopedMmap();

  void* operator*() { return ptr_; }

  size_t length() { return length_; }

 private:
  size_t length_;
  void* ptr_;
  #if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
  void* file_ = nullptr;
  void* map_ = nullptr;
  #else
  base::ScopedFile fd_;
  #endif
};

}  // namespace profiling
}  // namespace perfetto

#endif  // SRC_PROFILING_SYMBOLIZER_SCOPED_MMAP_H_
