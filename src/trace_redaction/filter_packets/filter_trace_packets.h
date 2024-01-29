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

#ifndef FILTER_TRACE_PACKETS_H
#define FILTER_TRACE_PACKETS_H

#include "../framework/framework.h"
#include "perfetto/ext/base/status_or.h"

namespace perfetto::trace_redaction {

/**
 * Goes through the trace, removing all trace packets (top-level filter) that
 * don't pass the context's `packet_allow_list` filter.
 */
class FilterTracePackets : public TransformPrimitive {
  base::Status Invoke(const Context& context,
                      std::string* packet_buffer) const override;
};

}  // namespace perfetto::trace_redaction

#endif  // FILTER_TRACE_PACKETS_H
