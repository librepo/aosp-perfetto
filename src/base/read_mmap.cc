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

#include "perfetto/ext/base/read_mmap.h"

#include <utility>

#include "perfetto/base/build_config.h"
#include "perfetto/ext/base/file_utils.h"

#if PERFETTO_BUILDFLAG(PERFETTO_OS_LINUX) ||   \
    PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID) || \
    PERFETTO_BUILDFLAG(PERFETTO_OS_APPLE)
#include <sys/mman.h>
#include <unistd.h>
#elif PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
#include <Windows.h>
#endif

namespace perfetto::base {

#if PERFETTO_BUILDFLAG(PERFETTO_OS_LINUX) ||   \
    PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID) || \
    PERFETTO_BUILDFLAG(PERFETTO_OS_APPLE)

// static
ScopedReadMmap ReadMmapHelper::FromFd(base::ScopedFile fd, size_t length) {
  ScopedReadMmap ret;
  if (!fd) {
    return ret;
  }
  void* ptr = mmap(nullptr, length, PROT_READ, MAP_PRIVATE, *fd, 0);
  if (ptr != MAP_FAILED) {
    ret.ptr_ = ptr;
    ret.length_ = length;
  }
  return ret;
}

ScopedReadMmap ReadMmapFilePart(const char* fname, size_t length) {
  auto fd = base::OpenFile(fname, O_RDONLY);
  if (!fd) {
    return ScopedReadMmap();
  }
  return ReadMmapHelper::FromFd(std::move(fd), length);
}

ScopedReadMmap ReadMmapWholeFile(const char* fname) {
  ScopedFile fd = base::OpenFile(fname, O_RDONLY);
  if (!fd) {
    return ScopedReadMmap();
  }
  auto file_size_offset = lseek(*fd, 0, SEEK_END);

  if (file_size_offset <= 0) {
    return ScopedReadMmap();
  }

  size_t file_size = static_cast<size_t>(file_size_offset);
  if (static_cast<decltype(file_size_offset)>(file_size) != file_size_offset) {
    return ScopedReadMmap();
  }

  lseek(*fd, 0, SEEK_SET);
  return ReadMmapHelper::FromFd(std::move(fd), file_size);
}

#elif PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
// static
ScopedReadMmap ReadMmapHelper::FromHandle(ScopedPlatformHandle file,
                                          size_t length) {
  ScopedReadMmap ret;
  ret.file_ = file.release();
  if (ret.file_ == nullptr || ret.file_ == INVALID_HANDLE_VALUE) {
    return ScopedReadMmap();
  }
  ret.map_ =
      CreateFileMapping(ret.file_, nullptr, PAGE_READONLY, 0, 0, nullptr);
  if (ret.map_ == nullptr || ret.map_ == INVALID_HANDLE_VALUE) {
    return ScopedReadMmap();
  }
  ret.ptr_ = MapViewOfFile(ret.map_, FILE_MAP_READ, 0, 0, length);
  if (ret.ptr_ == nullptr) {
    return ScopedReadMmap();
  }
  ret.length_ = length;
  return ret;
}

ScopedReadMmap ReadMmapFilePart(const char* fname, size_t length) {
  // This does not use base::OpenFile to avoid getting an exclusive lock.
  ScopedPlatformHandle file(CreateFileA(fname, GENERIC_READ, FILE_SHARE_READ,
                                        nullptr, OPEN_EXISTING,
                                        FILE_ATTRIBUTE_NORMAL, nullptr));
  return ReadMmapHelper::FromHandle(std::move(file), length);
}

ScopedReadMmap ReadMmapWholeFile(const char* fname) {
  // This does not use base::OpenFile to avoid getting an exclusive lock.
  ScopedPlatformHandle file(CreateFileA(fname, GENERIC_READ, FILE_SHARE_READ,
                                        nullptr, OPEN_EXISTING,
                                        FILE_ATTRIBUTE_NORMAL, nullptr));
  if (!file) {
    return ScopedReadMmap();
  }
  LARGE_INTEGER fs;
  fs.QuadPart = 0;
  if (!GetFileSizeEx(*file, &fs)) {
    return ScopedReadMmap();
  }

  size_t file_size = static_cast<size_t>(fs.QuadPart);
  if (static_cast<decltype(fs.QuadPart)>(file_size) != fs.QuadPart) {
    return ScopedReadMmap();
  }
  return ReadMmapHelper::FromHandle(std::move(file), file_size);
}
#else
// static
ScopedReadMmap ReadMmapHelper::FromFd(base::ScopedFile fd, size_t length) {
  return ScopedReadMmap();
}
ScopedReadMmap MmapFilePart(const char* fname, size_t length) {
  return ScopedReadMmap();
}
ScopedReadMmap MmapWholeFile(const char* fname) {
  return ScopedReadMmap();
}
#endif

}  // namespace perfetto::base
