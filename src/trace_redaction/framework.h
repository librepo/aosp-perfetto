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

#ifndef SRC_TRACE_REDACTION_FRAMEWORK_H_
#define SRC_TRACE_REDACTION_FRAMEWORK_H_

#include <string>
#include <vector>

#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {

// The context holds data extracted from the track. How the context is used
// depends on which primitive is accessing it:
//
//    - A `CollectPrimitive` reads data from the trace and writes low-level data
//      to the context.
//
//    - A `BuildPrimitive` reads low-level data from the context and writes
//      high-level to the context.
//
//    - A `TransformPrimitive` reads high-level data from the context and
//      modifies the trace.
class Context {
 public:
  // The package that should not be redacted. This must be populated before
  // running any primitives.
  std::string package_name;

  // The uid of the package with `package_name`. Because each package has its
  // own uid, there should only only be one matching package.
  std::optional<uint64_t> package_uid;
};

enum class Collecting : bool { kStop = false, kContinue = true };

// Responsible for extracting low-level data from the trace and storing it in
// the context.
class CollectPrimitive {
 public:
  virtual ~CollectPrimitive();

  // Processes a packet and writes low-level data to the context. Returns true
  // if the primitive wants more data (i.e. next packet).
  virtual base::StatusOr<Collecting> Invoke(
      const protos::pbzero::TracePacket::Decoder& packet,
      Context* context) const = 0;
};

// Responsible for converting low-level data from the context and storing it in
// the context (high-level data).
class BuildPrimitive {
 public:
  virtual ~BuildPrimitive();

  // Reads low-level data from the context and writes high-level data to the
  // context.
  virtual base::Status Invoke(Context* context) const = 0;
};

// Responsible for modifying trace packets using data from the context.
class TransformPrimitive {
 public:
  virtual ~TransformPrimitive();

  // Modifies a packet using data from the context.
  virtual base::Status Invoke(const Context& context,
                              std::string* packet_buffer) const = 0;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_FRAMEWORK_H_
