#ifndef INCLUDE_PERFETTO_BASE_SCOPED_READ_MMAP_H_
#define INCLUDE_PERFETTO_BASE_SCOPED_READ_MMAP_H_

#include <cstddef>

#include "perfetto/base/build_config.h"

namespace perfetto::base {

// RAII wrapper that holds ownership of an mmap()d area. Calls unmap() on
// destruction.
class ScopedReadMmap {
 public:
  ScopedReadMmap() {}
  ~ScopedReadMmap();
  ScopedReadMmap(ScopedReadMmap&& other);

  ScopedReadMmap& operator=(ScopedReadMmap&& other);

  // Returns a pointer to the mapped memory area. Only valid if `IsValid()` is
  // true.
  void* data() const { return ptr_; }

  // Returns true if this object contains a successfully mapped area.
  bool IsValid() const { return ptr_ != nullptr; }

  // Returns the length of the mapped area.
  size_t length() const { return length_; }

 private:
  ScopedReadMmap(const ScopedReadMmap&) = delete;
  ScopedReadMmap& operator=(const ScopedReadMmap&) = delete;

  friend class ReadMmapHelper;

  size_t length_ = 0;
  void* ptr_ = nullptr;
#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
  void* file_ = nullptr;
  void* map_ = nullptr;
#endif
};

}  // namespace perfetto::base

#endif  // INCLUDE_PERFETTO_BASE_SCOPED_READ_MMAP_H_
