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

#ifndef SRC_TRACE_REDACTION_FRAMEWORK_CONTEXT_H_
#define SRC_TRACE_REDACTION_FRAMEWORK_CONTEXT_H_

#include <optional>
#include <string>

#include "../components/timeline/timeline.h"

namespace perfetto::trace_redaction {

/**
 * `BuildPrimitive`s read data from the trace and store more accessible data in
 * the context.
 *
 * `TransformPrimitive`s read data from the context and modify the trace.
 */
class Context {
 public:
  /**
   * The package that should not be redacted. This must be populated before
   * running any primitives.
   */
  std::string package_name;

  std::optional<uint64_t> package_uid;

  /**
   * A timeline containing spans for every pid in the trace.
   */
  std::unique_ptr<Timeline> general_timeline_;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_FRAMEWORK_CONTEXT_H_
