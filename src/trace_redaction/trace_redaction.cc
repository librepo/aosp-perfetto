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

#include <string>

#include "framework/context.h"
#include "framework/primitive.h"
#include "include/perfetto/base/status.h"
#include "primitives/drop_trace_packets/primitive.h"
#include "primitives/find_package_info/primitive.h"

namespace perfetto::trace_redaction {

// TODO(vaage): The declaration should be moved to a public header.
class TraceRedaction {
 public:
  static perfetto::base::Status Redact(const std::string& package_name,
                                       std::string* raw_buffer);

 private:
  TraceRedaction() = default;
  ~TraceRedaction() = default;
};

perfetto::base::Status TraceRedaction::Redact(const std::string& package_name,
                                              std::string* raw_buffer) {
  // Order matters.
  const auto primitives = {
      FindPackageInfo,
      DropTracePackets,
  };

  Context context;
  context.package_name = package_name;

  Context* context_ptr = &context;

  for (const Primitive& primitive : primitives) {
    perfetto::base::Status status = primitive(context_ptr, raw_buffer);

    if (!status.ok()) {
      return status;
    }
  }

  return perfetto::base::OkStatus();
}

}  // namespace perfetto::trace_redaction
