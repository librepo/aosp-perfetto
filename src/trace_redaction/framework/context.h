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

#ifndef SRC_TRACE_REDACTION_FRAMEWORK_CONTEXT_H_
#define SRC_TRACE_REDACTION_FRAMEWORK_CONTEXT_H_

#include <memory>
#include <optional>
#include <string>

#include "src/trace_redaction/components/package_info.h"
#include "src/trace_redaction/components/timeline/timeline.h"

namespace perfetto::trace_redaction {

/**
 * Some components will be used to communicate the current state of the trace
 * structure. Those components are contained in the Volatile structure, making
 * it easier to understand their scope.
 */
struct Volatile {
  /**
   * When true, intern tables are compressed (their default state in a trace).
   * When false, the intern stables have be inflated, resulting in each pid
   * have their own value in the table.
   *
   * See `default_compact_sched_intern_table` and
   * `inflate_compact_sched_intern_table` for more information on how this work.
   */
  bool compressed_intern_tables = true;
};

/**
 * Primitives are stateless, but they work on this shared state. This allows
 * the primitives to depend on the context's state and not on each other (i.e.
 * it doesn't matter who add X to the context, it only matters that it was
 * added. Effectively this is the strategy patterns with a series of strategies
 * operating on a common state.
 */
class Context {
 public:
  /**
   * The package that should not be redacted. This must be populated before
   * running any primitives.
   */
  std::string package_name;

  /**
   * Package information for the package that should persist after redaction.
   */
  std::optional<PackageInfo> package_info;

  /**
   * Pid information across the whole trace. Any time a pid is needed, it should
   * be fetched via the timeline to account for pid recycling.
   */
  std::unique_ptr<Timeline> timeline;

  // Add additional context values here. All values should be std::optional or
  // std::unique_ptr so it is obvious if the value has been populated by a
  // primitive.

  /**
   * Wrapper around all volatile components. Unlike other components, volatile
   * components can change, even after they are written to the first time.
   *
   * See `Volatile` for more information.
   */
  Volatile volatile_components;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_FRAMEWORK_CONTEXT_H_
