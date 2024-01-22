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

#ifndef SRC_TRACE_REDACTION_PRIMITIVES_FIND_PACKAGE_INFO_FIND_PACKAGE_INFO_H_
#define SRC_TRACE_REDACTION_PRIMITIVES_FIND_PACKAGE_INFO_FIND_PACKAGE_INFO_H_

#include "../../framework/build_primitive.h"
#include "../../framework/context.h"
#include "include/perfetto/base/status.h"
#include "protos/perfetto/trace/trace.pbzero.h"

namespace perfetto::trace_redaction {

/**
 * Search the trace for the package uid matching the Context's package name.
 */
class FindPackageInfo : public BuildPrimitive {
 public:
  perfetto::base::Status Invoke(
      const protos::pbzero::Trace::Decoder& trace_decoder,
      Context* context) const override;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_PRIMITIVES_FIND_PACKAGE_INFO_FIND_PACKAGE_INFO_H_
