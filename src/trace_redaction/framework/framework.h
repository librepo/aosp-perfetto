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

#ifndef PERFETTO_TRACE_REDACTION_FRAMEWORK_H
#define PERFETTO_TRACE_REDACTION_FRAMEWORK_H

#include <string>
#include <vector>

#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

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

  /**
   * The filter of trace packets that should not be removed from the track. All
   * other packets should be removed.
   */
  std::vector<int32_t> packet_allow_list;

  /**
   * The filter of ftrace event packets that should not be removed from the
   * trace. All other ftrace events should be removed.
   */
  std::vector<int32_t> ftrace_event_allow_list;
};

/**
 * Collects per-packet information (packet-by-packet) and write it to a context
 * object. Returns true if the primitive should continue onto the next packet.
 */
class CollectPrimitive {
 public:
  virtual ~CollectPrimitive();

  [[nodiscard]] virtual base::StatusOr<bool> Invoke(
      const protos::pbzero::TracePacket_Decoder& packet,
      Context* context) const = 0;
};

/**
 * Reads low-level data from the context (collected by CollectPrimitives) and
 * write high-level data to the context.
 */
class BuildPrimitive {
 public:
  virtual ~BuildPrimitive();

  [[nodiscard]] virtual base::Status Invoke(Context* context) const = 0;
};

/**
 * Modifies the trace packets (packet-by-packet), using data from a context
 * object.
 */
class TransformPrimitive {
 public:
  virtual ~TransformPrimitive();

  /**
   * Modifies a packet using data from `context`. `packet_buffer` is the
   * raw packet buffer. Any modifications made to `packet_buffer` will be
   * passed unto later `TransformPrimitives`.
   */
  [[nodiscard]] virtual base::Status Invoke(const Context& context,
                                            std::string* packet_buffer) = 0;
};

}  // namespace perfetto::trace_redaction

#endif  // PERFETTO_TRACE_REDACTION_FRAMEWORK_H
