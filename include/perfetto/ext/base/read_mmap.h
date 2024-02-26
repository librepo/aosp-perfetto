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

#ifndef INCLUDE_PERFETTO_EXT_BASE_READ_MMAP_H_
#define INCLUDE_PERFETTO_EXT_BASE_READ_MMAP_H_

#include <cstddef>

#include "perfetto/base/build_config.h"
#include "perfetto/base/scoped_read_mmap.h"
#include "perfetto/ext/base/scoped_file.h"

namespace perfetto::base {

class ReadMmapHelper {
 public:
#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
  // Mmaps the first `length` bytes of `file` (a HANDLE returned by CreateFile).
  static ScopedReadMmap FromHandle(ScopedPlatformHandle file, size_t length);
#else
  // Mmaps the first `length` bytes of `fd`.
  static ScopedReadMmap FromFd(base::ScopedFile fd, size_t length);
#endif
};

// Tries to open `fname` and maps its first `length` bytes in memory.
ScopedReadMmap ReadMmapFilePart(const char* fname, size_t length);

// Tries to open `fname` and maps the whole file into memory.
ScopedReadMmap ReadMmapWholeFile(const char* fname);

}  // namespace perfetto::base

#endif  // INCLUDE_PERFETTO_EXT_BASE_READ_MMAP_H_
