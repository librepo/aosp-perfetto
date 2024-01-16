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

#ifndef SRC_TRACE_REDACTION_FRAMEWORK_TRANSFORM_PRIMITIVE_H_
#define SRC_TRACE_REDACTION_FRAMEWORK_TRANSFORM_PRIMITIVE_H_

#include <string>

#include "context.h"
#include "include/perfetto/base/status.h"

namespace perfetto::trace_redaction {

/**
 * Modifies the backing data for a packet. Instances of the primitive are
 * ephemeral, so storing data in the instances is okay.
 */
class TransformPrimitive {
 public:
  virtual ~TransformPrimitive();

  [[nodiscard]] virtual base::Status Invoke(const Context& context,
                                            std::string* packet_buffer) = 0;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_FRAMEWORK_TRANSFORM_PRIMITIVE_H_
