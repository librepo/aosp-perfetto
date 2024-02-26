#include "perfetto/base/scoped_read_mmap.h"

#include <utility>

#if PERFETTO_BUILDFLAG(PERFETTO_OS_LINUX) ||   \
    PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID) || \
    PERFETTO_BUILDFLAG(PERFETTO_OS_APPLE)
#include <sys/mman.h>
#elif PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
#include <Windows.h>
#endif

namespace perfetto::base {

ScopedReadMmap::ScopedReadMmap(ScopedReadMmap&& other) {
  *this = std::move(other);
}

ScopedReadMmap& ScopedReadMmap::operator=(ScopedReadMmap&& other) {
  ptr_ = other.ptr_;
  other.ptr_ = nullptr;
  length_ = other.length_;
  other.length_ = 0;
#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
  file_ = other.file_;
  other.file_ = nullptr;
  map_ = other.map_;
  other.map_ = nullptr;
#endif
  return *this;
}

#if PERFETTO_BUILDFLAG(PERFETTO_OS_LINUX) ||   \
    PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID) || \
    PERFETTO_BUILDFLAG(PERFETTO_OS_APPLE)

ScopedReadMmap::~ScopedReadMmap() {
  if (ptr_) {
    munmap(ptr_, length_);
  }
}

#elif PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
ScopedReadMmap::~ScopedReadMmap() {
  if (ptr_ != nullptr) {
    UnmapViewOfFile(ptr_);
  }
  if (map_ != nullptr && map_ != INVALID_HANDLE_VALUE) {
    CloseHandle(map_);
  }
  if (file_ != nullptr && file_ != INVALID_HANDLE_VALUE) {
    CloseHandle(file_);
  }
}
#else
ScopedReadMmap::~ScopedReadMmap() {}
#endif

}  // namespace perfetto::base
