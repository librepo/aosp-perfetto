/*
 * Copyright (C) 2018 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_BASE_FILE_H_
#define INCLUDE_PERFETTO_EXT_BASE_FILE_H_

#include <stddef.h>

#include <string>

#include "perfetto/base/build_config.h"
#include "perfetto/base/export.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/scoped_file.h"

namespace perfetto {
namespace base {

class PERFETTO_EXPORT File {
 public:
  struct CommonArgs {
    bool quiet = false;
  };
  struct OpenArgs : public CommonArgs {};
  struct CreateArgs : public CommonArgs {
    bool temp_file = false;
  };
  static File Open(const std::string& path, const OpenArgs&);
  static File Create(const std::string& path, const CreateArgs&);

  File(File&&) noexcept;
  File& operator=(File&&) noexcept;

  // Disable copy.
  File(const File&) = delete;
  File& operator=(const File&) = delete;

  explicit operator bool() const { return !!handle_; }
  ssize_t Read(void* dst, size_t size);
  size_t GetSize();
  Optional<std::string> ReadAll();

  void Close();
  void* MemoryMap();
  void MemoryUnmap();

 private:
  File(ScopedPlatformHandle, const std::string& path, bool quiet);

  ScopedPlatformHandle handle_;
  std::string path_;
  bool quiet_ = false;
  void* mmap_addr_ = nullptr;
  size_t mmap_len_ = 0;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FILE_UTILS_H_
