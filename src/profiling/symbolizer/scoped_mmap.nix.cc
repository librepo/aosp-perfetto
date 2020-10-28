
/*
 * Copyright (C) 2020 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "src/profiling/symbolizer/scoped_mmap.h"

#include <memory>

namespace perfetto {
namespace profiling {

ScopedMmap::ScopedMmap(const char* fname,
                        void* addr,
                        size_t length,
                        int prot,
                        int flags,
                        off_t offset): length_(length), fd_(base::OpenFile(symbol_file, O_RDONLY)) {
                          if (!fd_) {
                            PERFETTO_PLOG("Failed to open %s", fname);
                            return;
                          }
                            ptr_ = mmap(addr, length, prot, flags, fd_, offset);
                        }

ScopedMmap::~ScopedMmap() {
  if (ptr_ != MAP_FAILED)
    munmap(ptr_, length_);
}

}  // namespace profiling
}  // namespace perfetto