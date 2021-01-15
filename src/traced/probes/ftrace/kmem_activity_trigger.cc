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

#include "src/traced/probes/ftrace/kmem_activity_trigger.h"

#include <unistd.h>

#include <chrono>
#include <string>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/file_utils.h"
#include "src/traced/probes/ftrace/ftrace_controller.h"
#include "src/traced/probes/ftrace/ftrace_procfs.h"
#include "src/traced/probes/probes_producer.h"

namespace perfetto {
namespace {

static constexpr size_t kPerCpuTraceBufferSizeInPages = 1;
static constexpr char kTriggerName[] = "kmem_activity";

void InitKmemActivityTrigger(base::TaskRunner* task_runner,
                             FtraceProcfs* ftrace_procfs) {
  if (!ftrace_procfs) {
    PERFETTO_LOG("kmem_activity ftrace_procfs is null");
    return;
  }

  if (!task_runner) {
    PERFETTO_LOG("kmem_activity task_runner is null");
    return;
  }

  ftrace_procfs->SetCpuBufferSizeInPages(kPerCpuTraceBufferSizeInPages);

  // Enable mm trace events
  ftrace_procfs->EnableEvent("vmscan", "mm_vmscan_kswapd_wake");
  ftrace_procfs->EnableEvent("vmscan", "mm_vmscan_direct_reclaim_begin");
  ftrace_procfs->EnableEvent("compaction", "mm_compaction_begin");

  ftrace_procfs->EnableTracing();

  size_t num_cpus = ftrace_procfs->NumberOfCpus();
  std::vector<base::ScopedFile> trace_pipe_fds;

  for (size_t cpu = 0; cpu < num_cpus; cpu++) {
    base::ScopedFile scoped_fd = ftrace_procfs->OpenPipeForCpu(cpu);
    if (!scoped_fd) {
      PERFETTO_PLOG("Failed to open trace_pipe_raw for cpu %zu", cpu);
      continue;
    }
    int watch_fd = dup(scoped_fd.get());
    task_runner->AddFileDescriptorWatch(watch_fd, [ftrace_procfs]() {
      ProbesProducer* probes_producer = ProbesProducer::GetInstance();
      if (probes_producer)
        probes_producer->ActivateTrigger(kTriggerName);
      ftrace_procfs->ClearTrace();
    });
  }
}

}  // namespace

std::unique_ptr<FtraceProcfs> KmemFtraceProcfs() {
  size_t index = 0;
  std::unique_ptr<FtraceProcfs> ftrace_procfs = nullptr;
  while (!ftrace_procfs && FtraceController::kTracingPaths[index]) {
    std::string root = FtraceController::kTracingPaths[index++] +
                       std::string("instances/mm_events/");
    ftrace_procfs = FtraceProcfs::Create(root);
  }
  return ftrace_procfs;
}

void StartKmemTriggerThread(base::TaskRunner* task_runner,
                            FtraceProcfs* ftrace_procfs) {
  task_runner->PostTask([task_runner, ftrace_procfs]() {
    InitKmemActivityTrigger(task_runner, ftrace_procfs);
  });
}

}  // namespace perfetto
