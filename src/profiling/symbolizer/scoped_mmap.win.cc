
#include "scoped_mmap.h"

#define WIN_LEAN_AND_MEAN
#include <Windows.h>

namespace perfetto {
namespace profiling {

ScopedMmap::ScopedMmap(const char* fName,
            void* addr,
            size_t length,
            int prot, // unused
            int flags, // unused
            off_t offset)
    : length_(length), ptr_(nullptr) {
      file_ = CreateFileA(fName,
                          GENERIC_READ,
                          FILE_SHARE_READ,
                          NULL,
                          OPEN_EXISTING,
                          FILE_ATTRIBUTE_NORMAL,
                          NULL);
      if (file_ == INVALID_HANDLE_VALUE) {
          PERFETTO_DLOG("Failed to open file: %s", fName);
          return;
      }
      map_ = CreateFileMapping(file_, NULL, PAGE_READONLY, 0, 0, NULL);
      if (map_ == INVALID_HANDLE_VALUE) {
          PERFETTO_DLOG("Failed to mmap file");
          return;
      }
      ptr_ = MapViewOfFile(map_, FILE_MAP_READ, 0, 0, length);
      if (ptr_ == nullptr) {
        PERFETTO_DLOG("Failed to map view of file");
      }
    }



ScopedMmap::~ScopedMmap() {
  if (ptr_ != nullptr && ptr_ != INVALID_HANDLE_VALUE) {
    UnmapViewOfFile(ptr_);
  }
  if (map_ != nullptr && map_ != INVALID_HANDLE_VALUE) {
    CloseHandle(map_);
  }
  if (file_ != nullptr && file_ != INVALID_HANDLE_VALUE) {
    CloseHandle(file_);
  }
}

}  // namespace profiling
}  // namespace perfetto