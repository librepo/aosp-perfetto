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

#include <cstddef>
#include <utility>

namespace perfetto::base {

class ScopedReadMmap {
 public:
  // RAII wrapper that takes ownership of the mmap()d area pointed by `ptr`.
  // Calls unmap() on destruction.
  explicit ScopedReadMmap(void* ptr = nullptr, size_t length = 0)
      : length_(length), ptr_(ptr) {}
  ~ScopedReadMmap();
  ScopedReadMmap(ScopedReadMmap&& other) { *this = std::move(other); }

  ScopedReadMmap& operator=(ScopedReadMmap&& other) {
    std::swap(ptr_, other.ptr_);
    std::swap(length_, other.length_);
    return *this;
  }

  // Returns a pointer to the mapped memory area. Only valid if `IsValid()` is
  // true.
  void* data() const { return ptr_; }

  // Returns true if this object contains a successfully mapped area.
  bool IsValid() const { return ptr_ != nullptr; }

  // Returns the length of the mapped area.
  size_t length() const { return length_; }

  // This object will not own the mapped area anymore.
  void Release() {
    ptr_ = nullptr;
    length_ = 0;
  }

 private:
  ScopedReadMmap(const ScopedReadMmap&) = delete;
  ScopedReadMmap& operator=(const ScopedReadMmap&) = delete;

  size_t length_ = 0;
  void* ptr_ = nullptr;
};

// Tries to open `fname` and maps its first `length` bytes in memory.
ScopedReadMmap ReadMmapFilePart(const char* fname, size_t length);

// Tries to open `fname` and maps the whole file into memory.
ScopedReadMmap ReadMmapWholeFile(const char* fname);

}  // namespace perfetto::base

#endif  // SRC_BASE_SCOPED_READ_MMAP_H_
