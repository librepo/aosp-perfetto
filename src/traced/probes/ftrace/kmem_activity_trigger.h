/*
 * Copyright (C) 2021 The Android Open Source Project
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

#ifndef SRC_TRACED_PROBES_FTRACE_KMEM_ACTIVITY_TRIGGER_H_
#define SRC_TRACED_PROBES_FTRACE_KMEM_ACTIVITY_TRIGGER_H_

#include "perfetto/base/task_runner.h"

namespace perfetto {
namespace kmem_activity {

// Utility function for setting up kmem_activity trigger
// kmem_activity trigger fires once there is detected memory pressure.
// A state of memory pressure is considered to be when any of the
// following memory paths are active:
//  - Kswapd
//  - Direct Reclaim
//  - MM Compaction
//  These events are detected by the corresponding trace points
//  enabled on a separate trace instance.

void InitKmemActivityTrigger(base::TaskRunner* task_runner);

}  // namespace kmem_activity
}  // namespace perfetto

#endif  // SRC_TRACED_PROBES_FTRACE_KMEM_ACTIVITY_TRIGGER_H_
