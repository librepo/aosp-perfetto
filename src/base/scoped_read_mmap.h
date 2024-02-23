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

#ifndef SRC_BASE_SCOPED_READ_MMAP_H_
#define SRC_BASE_SCOPED_READ_MMAP_H_

#include "perfetto/ext/base/scoped_file.h"

namespace perfetto::base {

class ScopedReadMmap {
 public:
  // Tries to open `fname` and maps its first `length` bytes in memory.
  ScopedReadMmap(const char* fname, size_t length);
  // Tries to open `fname` and maps the whole file into memory.
  explicit ScopedReadMmap(const char* fname);
  ~ScopedReadMmap();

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
  ScopedReadMmap(ScopedReadMmap&&) = delete;
  ScopedReadMmap& operator=(ScopedReadMmap&&) = delete;

#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
  void Init(void*, size_t length);
#else
  void Init(base::ScopedFile, size_t length);
#endif

  size_t length_ = 0;
  void* ptr_ = nullptr;
#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
  void* file_ = nullptr;
  void* map_ = nullptr;
#else
  base::ScopedFile fd_;
#endif
};

}  // namespace perfetto::base

#endif  // SRC_BASE_SCOPED_READ_MMAP_H_
