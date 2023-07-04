/*
 * Copyright (C) 2023 The Android Open Source Project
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
#ifndef SRC_TRACE_PROCESSOR_UTIL_REGEX_H_
#define SRC_TRACE_PROCESSOR_UTIL_REGEX_H_

#include <regex.h>
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/status_or.h"

namespace perfetto {
namespace trace_processor {
namespace regex {

constexpr bool IsRegexSupported() {
#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
  return false;
#else
  return true;
#endif
}

#if !PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)

inline int regfreewrap(regex_t* ptr) {
  regfree(ptr);
  delete ptr;
  return 0;
}
using ScopedRegex = base::ScopedResource<regex_t*, regfreewrap, nullptr>;

inline base::StatusOr<ScopedRegex> GetRegex(const char* pattern) {
  ScopedRegex regex(new regex_t());
  if (regcomp(regex.get(), pattern, 0)) {
    return base::ErrStatus("Regex pattern '%s' is malformed.", pattern);
  }
  return std::move(regex);
}

inline bool RegexSearch(const ScopedRegex& regex, const char* s) {
  return regexec(regex.get(), s, 0, nullptr, 0) == 0;
}

#endif
}  // namespace regex

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_UTIL_REGEX_H_
