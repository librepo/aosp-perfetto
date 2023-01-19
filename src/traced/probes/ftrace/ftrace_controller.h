/*
 * Copyright (C) 2017 The Android Open Source Project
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

#ifndef SRC_TRACED_PROBES_FTRACE_FTRACE_CONTROLLER_H_
#define SRC_TRACED_PROBES_FTRACE_FTRACE_CONTROLLER_H_

#include <stdint.h>
#include <unistd.h>

#include <bitset>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/paged_memory.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/ext/tracing/core/basic_types.h"
#include "src/traced/probes/ftrace/cpu_reader.h"
#include "src/traced/probes/ftrace/ftrace_config_utils.h"

namespace perfetto {

class FtraceConfigMuxer;
class FtraceDataSource;
class FtraceProcfs;
class LazyKernelSymbolizer;
class ProtoTranslationTable;
struct FtraceStats;

// Method of last resort to reset ftrace state.
bool HardResetFtraceState();

// Stores the a snapshot of the timestamps from ftrace's trace clock
// and CLOCK_BOOTITME.
//
// This is used when the "boot" (i.e. CLOCK_BOOTITME) is not available
// for timestamping trace events (on Android O- and 3.x Linux kernels).
// Trace processor can use this data to sync clocks just as it would
// with ClockSnapshot packets.
struct FtraceClockSnapshot {
  // The timestamp according to the ftrace clock.
  int64_t ftrace_clock_ts = 0;

  // The timestamp according to CLOCK_BOOTTIME.
  int64_t boot_clock_ts = 0;
};

// Utility class for controlling ftrace.
class FtraceController {
 public:
  class Observer {
   public:
    virtual ~Observer();
    virtual void OnFtraceDataWrittenIntoDataSourceBuffers() = 0;
  };

  // The passed Observer must outlive the returned FtraceController instance.
  static std::unique_ptr<FtraceController> Create(base::TaskRunner*,
                                                  Observer*,
                                                  bool preserve_ftrace_buffer);
  virtual ~FtraceController();

  bool AddDataSource(FtraceDataSource*) PERFETTO_WARN_UNUSED_RESULT;
  bool StartDataSource(FtraceDataSource*);
  void RemoveDataSource(FtraceDataSource*);

  // Force a read of the ftrace buffers. Will call OnFtraceFlushComplete() on
  // all |started_data_sources_|.
  void Flush(FlushRequestID);

  // Will need an argument for which data source or instance it's called. Maybe
  // just remember the instance in in ftrace_data_source.h.
  void DumpFtraceStats(FtraceStats*);

  base::WeakPtr<FtraceController> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }

 protected:
  // Protected for testing.
  FtraceController(std::unique_ptr<FtraceProcfs>,
                   std::unique_ptr<ProtoTranslationTable>,
                   std::unique_ptr<FtraceConfigMuxer>,
                   base::TaskRunner*,
                   Observer*);

  // Protected and virtual for testing.
  virtual uint64_t NowMs() const;

 private:
  friend class TestFtraceController;

  struct PerCpuState {
    PerCpuState(std::unique_ptr<CpuReader> _reader, size_t _period_page_quota)
        : reader(std::move(_reader)), period_page_quota(_period_page_quota) {}
    std::unique_ptr<CpuReader> reader;
    size_t period_page_quota = 0;
  };

  FtraceController(const FtraceController&) = delete;
  FtraceController& operator=(const FtraceController&) = delete;

  // Periodic task that reads all per-cpu ftrace buffers.
  void ReadTick(int generation);

  uint32_t GetDrainPeriodMs();

  void StartIfNeeded(std::string instance_name);
  void StopIfNeeded(std::string instance_name);

  void MaybeSnapshotFtraceClock();

  struct FtraceInstanceState;
  FtraceInstanceState* GetOrCreateInstanceState(const std::string& name);
  void CreateCpuReaders(FtraceInstanceState* instance);

  base::TaskRunner* const task_runner_;
  Observer* const observer_;
  // Fine to share since everything is on one thread:
  base::PagedMemory parsing_mem_;
  std::unique_ptr<LazyKernelSymbolizer> symbolizer_;
  std::unique_ptr<ProtoTranslationTable> table_;
  bool retain_ksyms_on_stop_ = false;

  // Used to keep track of whether the repeating ReadTick task is outdated.  If
  // we use a single ReadTick for all instances (ignoring the drain_period_ms
  // for the instance data sources), then fine to keep one generation.
  // Otherwise we'll need to move this into FtraceInstanceState.
  int generation_ = 0;

  // moved from muxer since now there can be >1 muxers, while these ids should
  // stay unique
  FtraceConfigId next_cfg_id_ = 1;

  // All data sources. Are they even necessary if the muxers keep track of the
  // same (per instance)? Iterating over all muxers and summing their DS set
  // sizes wouldn't be expensive
  std::set<FtraceDataSource*> data_sources_;
  std::set<FtraceDataSource*> started_data_sources_;

  struct FtraceInstanceState {
    FtraceInstanceState(std::unique_ptr<FtraceProcfs> tracefs,
                        std::unique_ptr<FtraceConfigMuxer> muxer);

    std::unique_ptr<FtraceProcfs> ftrace_procfs_;
    std::unique_ptr<FtraceConfigMuxer> ftrace_config_muxer_;
    // empty if inactive:
    std::vector<PerCpuState> per_cpu_;
  };
  FtraceInstanceState primary_;  // always created with the controller
  std::map<std::string, FtraceInstanceState> secondary_instances_;

  // just for non-boot clock snapshotting, skip support for v0
  base::ScopedFile cpu_zero_stats_fd_;
  std::unique_ptr<FtraceClockSnapshot> ftrace_clock_snapshot_;

  base::WeakPtrFactory<FtraceController> weak_factory_;  // Keep last.
};

}  // namespace perfetto

#endif  // SRC_TRACED_PROBES_FTRACE_FTRACE_CONTROLLER_H_
