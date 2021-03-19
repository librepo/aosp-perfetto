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

#ifndef SRC_TRACE_PROCESSOR_TABLES_CHROME_THREAD_SLICE_TABLES_H_
#define SRC_TRACE_PROCESSOR_TABLES_CHROME_THREAD_SLICE_TABLES_H_

#include "src/trace_processor/tables/macros.h"
#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace tables {

// @param slice_id {@joinable slice.id}
// @param thread_instruction_count The value of the CPU instruction counter at
// the start of @param slice_id slice.
// @param thread_instruction_delta The change in value from
// @param thread_instruction_count to the end of @param slice_id slice.
#define PERFETTO_TP_CHROME_THREAD_SLICE_DEF(NAME, PARENT, C) \
  NAME(ChromeThreadSliceTable, "chrome_thread_slice")        \
  PERFETTO_TP_ROOT_TABLE(PARENT, C)                          \
  C(SliceTable::Id, slice_id)                                \
  C(int64_t, thread_ts)                                      \
  C(int64_t, thread_dur)                                     \
  C(int64_t, thread_instruction_count)                       \
  C(int64_t, thread_instruction_delta)

PERFETTO_TP_TABLE(PERFETTO_TP_CHROME_THREAD_SLICE_DEF);

}  // namespace tables
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_CHROME_THREAD_SLICE_TABLES_H_
