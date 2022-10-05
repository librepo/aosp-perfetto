/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACED_PROBES_FTRACE_FTRACE_PRINT_FILTER_H_
#define SRC_TRACED_PROBES_FTRACE_FTRACE_PRINT_FILTER_H_

#include <string>
#include <vector>

namespace perfetto {
namespace protos {
namespace gen {
class FtraceConfig_PrintFilter;
}  // namespace gen
}  // namespace protos

class FtracePrintFilter {
 public:
  // Builds a filter from a proto config.
  explicit FtracePrintFilter(const protos::gen::FtraceConfig_PrintFilter&);

  // Returns true if a string is allowed by this filter, false otherwise.
  // The string begins at `start` and terminates after `size` bytes, or at the
  // first '\0' byte, whichever comes first.
  bool IsAllowed(const char* start, size_t size) const;

 private:
  // If the first character of a string is contained in `filter_chars_`, the
  // string matches the filter.
  std::string filter_chars_;
  // If true, a string will be allowed if and only if it matches the filter.
  // If false, a string will be disallowed if and only if it matches the filter.
  bool filter_allow_ = false;
};

}  // namespace perfetto

#endif  // SRC_TRACED_PROBES_FTRACE_FTRACE_PRINT_FILTER_H_
