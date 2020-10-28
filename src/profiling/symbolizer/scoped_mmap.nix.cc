

#include "scoped_mmap.h"

#include <memory>

namespace perfetto {
namespace profiling {

ScopedMmap::ScopedMmap(const char* fname,
                        void* addr,
                        size_t length,
                        int prot,
                        int flags,
                        off_t offset): length_(length), fd_(base::OpenFile(symbol_file, O_RDONLY)) {
                            ptr_ = mmap(addr, length, prot, flags, fd_, offset);
                        } 

ScopedMmap::~ScopedMmap() {
  if (ptr_ != MAP_FAILED)
    munmap(ptr_, length_);
}

}  // namespace profiling
}  // namespace perfetto