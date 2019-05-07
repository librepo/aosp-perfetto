/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_PUBLIC_INTERNAL_BASIC_TYPES_H_
#define INCLUDE_PERFETTO_PUBLIC_INTERNAL_BASIC_TYPES_H_

#include <stddef.h>
#include <stdint.h>

namespace perfetto {
namespace internal {

using BufferId = uint16_t;  // TODO static_assert that it doesn't diverge.

// Max concurrent tracing sessions.
constexpr size_t kMaxSessions = 8;

// Max numbers of data sources that can be registered in a process.
constexpr size_t kMaxDataSources = 32;


}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_INTERNAL_BASIC_TYPES_H_
