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

namespace perfetto {
namespace protos {
namespace gen {
class FtraceConfig_PrintFilter;
}  // namespace gen
}  // namespace protos

struct FtracePrintFilter {
  // TODO: factory that returns an Optional<FtracePrintFilter>?
  explicit FtracePrintFilter(const protos::gen::FtraceConfig_PrintFilter&);

  bool KeepPrintEvent(const uint8_t* start, const uint8_t* end);

  bool IsAllowed(char) const;



  uint16_t print_event_id = 42; // TODO: make this be filled by ctor, by
                                // querying ProtoTranslationTable (once per
                                // SetupDataSource is fine)
  size_t buf_field_offset = 42; // TODO: ditto

  // consider a wider stackstring here, we want SSO in 99.999999% of cases
  std::string allow_types;
  std::string deny_types;
  bool default_allow = false;
};

}  // namespace perfetto

#endif  // SRC_TRACED_PROBES_FTRACE_FTRACE_PRINT_FILTER_H_
