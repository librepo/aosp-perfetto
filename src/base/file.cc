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

#if 0

#include "perfetto/ext/base/file.h"

#include "perfetto/base/build_config.h"
#include "perfetto/base/logging.h"
#include "perfetto/base/platform_handle.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/utils.h"

#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
#include <Windows.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace perfetto {
namespace base {

File::File(ScopedPlatformHandle handle, const std::string& path, bool quiet) : handle_(std::move(handle)), path_(path), quiet_(quiet) {
  if (!handle_ && !quiet_)
    PERFETTO_PLOG("Failed to open %s", path_.c_str());
}

File::File(File&&) noexcept = default;
File& File::operator=(File&&) noexcept = default;

// static
File File::Open(const std::string& path, const File::OpenArgs& args) {
  ScopedPlatformHandle handle(
      ::CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
  return File(std::move(handle), path, args.quiet);
}

// static
File File::Create(const std::string& path, const File::CreateArgs& args) {
  DWORD attrs =
      FILE_ATTRIBUTE_NORMAL | (args.temp_file ? FILE_ATTRIBUTE_TEMPORARY : 0);
  ScopedPlatformHandle handle(
      ::CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                    FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS,
                    attrs, nullptr));
  if (!handle && !args.quiet)
    PERFETTO_PLOG("Failed to create %s", path.c_str());
  return File(std::move(handle), path, args.quiet);
}

Optional<std::string> File::ReadAll() {
  std::string contents;
  if (!ReadPlatformHandle(*handle_, &contents))
    return Optional<std::string>();
  return contents;
}

ssize_t File::Read(void* dst, size_t size) {
  DWORD bytes_read = 0;
  bool res = ::ReadFile(*handle_, dst, size, &bytes_read, nullptr);
  if (!res) {
    return -1;
  }

}


}  // namespace base
}  // namespace perfetto
#endif
