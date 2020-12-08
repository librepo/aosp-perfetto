/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef SRC_PROFILING_COMMON_PROFILER_GUARDRAILS_H_
#define SRC_PROFILING_COMMON_PROFILER_GUARDRAILS_H_

#include <map>

#include <fcntl.h>
#include <inttypes.h>

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/tracing/core/basic_types.h"
#include "src/profiling/common/proc_utils.h"

namespace perfetto {
namespace profiling {

base::Optional<uint64_t> GetCputimeSec();
// For testing.
base::Optional<uint64_t> GetCputimeSec(base::ScopedFile stat_fd);

class ProfilerCpuGuardrails {
 public:
  class Delegate {
   public:
    virtual uint64_t GetCpuGuardrailSecs() const = 0;
    virtual base::Optional<uint64_t> GetCpuStartSecs() const = 0;
    virtual ~Delegate();
  };

  explicit ProfilerCpuGuardrails() {
    opt_cputime_sec_ = GetCputimeSec();
    if (!opt_cputime_sec_) {
      PERFETTO_ELOG("Failed to get CPU time.");
    }
  }

  // For testing.
  explicit ProfilerCpuGuardrails(base::ScopedFile stat_fd) {
    opt_cputime_sec_ = GetCputimeSec(std::move(stat_fd));
    if (!opt_cputime_sec_) {
      PERFETTO_ELOG("Failed to get CPU time.");
    }
  }

  bool DataSourceOverCpu(const Delegate* ds);

 private:
  base::Optional<uint64_t> opt_cputime_sec_;
};

class ProfilerMemoryGuardrails {
 public:
  class Delegate {
   public:
    virtual uint32_t GetMemoryGuardrailKb() const = 0;
    virtual ~Delegate();
  };

  ProfilerMemoryGuardrails()
      : ProfilerMemoryGuardrails(
            base::OpenFile("/proc/self/status", O_RDONLY)) {}

  // For testing.
  explicit ProfilerMemoryGuardrails(base::ScopedFile status_fd) {
    std::string status;
    if (base::ReadFileDescriptor(*status_fd, &status))
      anon_and_swap_ = GetRssAnonAndSwap(status);

    if (!anon_and_swap_) {
      PERFETTO_ELOG("Failed to read memory usage.");
      return;
    }
  }

  bool DataSourceOverMemory(const Delegate* ds);

 private:
  base::Optional<uint32_t> anon_and_swap_;
};

}  // namespace profiling
}  // namespace perfetto

#endif  // SRC_PROFILING_COMMON_PROFILER_GUARDRAILS_H_
