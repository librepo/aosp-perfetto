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

#ifndef SRC_TRACE_REDACTION_PRIMITIVES_FIND_PACKAGE_INFO_PRIMITIVE_H_
#define SRC_TRACE_REDACTION_PRIMITIVES_FIND_PACKAGE_INFO_PRIMITIVE_H_

#include <string>

#include "perfetto/base/status.h"
#include "src/trace_redaction/framework/context.h"
#include "src/trace_redaction/framework/primitive.h"

namespace perfetto::trace_redaction {

/**
 * Searches through the package lists to find package information, using the
 * package name as the only input.
 *
 * Reads:  context.package_name
 * Writes: context.package_info
 */
base::Status FindPackageInfo(Context*, std::string* raw_buffer);

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_PRIMITIVES_FIND_PACKAGE_INFO_PRIMITIVE_H_
