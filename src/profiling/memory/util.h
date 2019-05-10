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

#ifndef SRC_PROFILING_MEMORY_UTIL_H_
#define SRC_PROFILING_MEMORY_UTIL_H_

#include "perfetto/base/logging.h"

#if PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID)

// log to heapprofd_out without filename / line information. This gets grepped
// by the heap_profile script and shown to the user. Also log to perfetto with
// that information, so it's easier for debugging.
#define HEAPPROFD_PRINT(fmt, ...)                                    \
  do {                                                               \
    __android_log_print(                                              \
        (ANDROID_LOG_INFO, "heapprofd_out", "%s " fmt, __VA_ARGS__);  \
    PERFETTO_LOG(fmt, __VA_ARGS__);                                  \
  } while (0)

#else

#define HEAPPROFD_PRINT(fmt, ...) PERFETTO_LOG(fmt, __VA_ARGS__)

#endif
#endif  // SRC_PROFILING_MEMORY_UTIL_H_
