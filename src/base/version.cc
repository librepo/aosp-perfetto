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

#include "perfetto/ext/base/version.h"

#include "perfetto/base/build_config.h"

#if PERFETTO_BUILDFLAG(PERFETTO_VERSION_GEN)
#include "perfetto_version.gen.h"
#else
#define PERFETTO_VERSION_RELEASE() "v0.0"
#define PERFETTO_VERSION_GIT_SHA1() "unknown"
#define PERFETTO_VERSION_GIT_DELTA() ""
#endif

namespace perfetto {
namespace base {

const char* GetVersionString() {
  static const char* version_str = [] {
    static constexpr size_t kMaxLen = 256;
    char* version = new char[kMaxLen + 1];

    if (strcmp(PERFETTO_VERSION_GIT_DELTA(), "") == (0)) {
      // If the git information is missing (e.g. in Bazel builds), just
      // print v9.0.
      snprintf(version, kMaxLen, "Perfetto %s (%s)", PERFETTO_VERSION_RELEASE(),
               PERFETTO_VERSION_GIT_SHA1());

    } else {
      // Otherwise v9.0.42 where 42 is the number of CLs from v9.0..HEAD.
      snprintf(version, kMaxLen, "Perfetto %s.%s (%s)",
               PERFETTO_VERSION_RELEASE(), PERFETTO_VERSION_GIT_DELTA(),
               PERFETTO_VERSION_GIT_SHA1());
    }
    return version;
  }();
  return version_str;
}

}  // namespace base
}  // namespace perfetto
