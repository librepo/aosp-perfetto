/*
 * Copyright (C) 2024 The Android Open Source Project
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

#ifndef SRC_TRACE_REDACTION_COMPONENTS_PACKAGE_INFO_H_
#define SRC_TRACE_REDACTION_COMPONENTS_PACKAGE_INFO_H_

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace perfetto::trace_redaction {

class PackageInfo {
 public:
  PackageInfo(std::string name, int32_t uid)
      : name_(std::move(name)), uid_(uid) {}

  [[nodiscard]] const std::string& name() const { return name_; }

  [[nodiscard]] int32_t uid() const { return uid_; }

 private:
  /**
   * The package name as found in the trace.
   */
  std::string name_ = "";

  /**
   * App android apps are users. If a process in the process tree will have a
   * uid, connecting it to the app.
   */
  int32_t uid_ = 0;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_COMPONENTS_PACKAGE_INFO_H_
