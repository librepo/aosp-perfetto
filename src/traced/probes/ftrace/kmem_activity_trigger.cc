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

#include <sys/epoll.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <vector>

#include "perfetto/ext/base/file_utils.h"
#include "src/perfetto_cmd/trigger_producer.h"
#include "src/traced/probes/ftrace/ftrace_controller.h"
#include "src/traced/probes/ftrace/kmem_activity_trigger.h"

namespace perfetto {
namespace kmem_activity {

static constexpr std::chrono::milliseconds kSleepTime(360000);  // 6 minutes
static constexpr size_t kPerCpuTraceBufferSizeKb = 4;
static constexpr char kTriggerName[] = "kmem_activity";
static constexpr const char* kMmTraceEvents[] = {
    "vmscan/mm_vmscan_kswapd_wake",
    "vmscan/mm_vmscan_direct_reclaim_begin",
    "compaction/mm_compaction_begin",
};

static bool PathExists(const std::string& path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0;
}

static size_t NumberOfCpus() {
  return static_cast<size_t>(sysconf(_SC_NPROCESSORS_CONF));
}

static void SetPerCpuTraceBufferSizeKb() {
  WriteToFile("/sys/kernel/debug/tracing/instances/mm_events/buffer_size_kb",
              std::to_string(kPerCpuTraceBufferSizeKb).c_str());
  WriteToFile("/sys/kernel/tracing/instances/mm_events/buffer_size_kb",
              std::to_string(kPerCpuTraceBufferSizeKb).c_str());
}

static void EnableMmTraceEvents() {
  for (const std::string& event : kMmTraceEvents) {
    std::string path = "/sys/kernel/debug/tracing/instances/mm_events/events/" +
                       event + "/enable";
    WriteToFile(path.c_str(), "1");
    path =
        "/sys/kernel/tracing/instances/mm_events/events/" + event + "/enable";
    WriteToFile(path.c_str(), "1");
  }
}

static void SetTracingOn() {
  WriteToFile("/sys/kernel/debug/tracing/instances/mm_events/tracing_on", "1");
  WriteToFile("/sys/kernel/tracing/instances/mm_events/tracing_on", "1");
}

static void ClearTraceBuffers() {
  ClearFile("/sys/kernel/debug/tracing/instances/mm_events/trace");
  ClearFile("/sys/kernel/tracing/instances/mm_events/trace");
}

static bool ActivateTrigger(base::TaskRunner* task_runner) {
  std::vector<std::string> triggers_to_activate = {kTriggerName};

  std::mutex finished_mutex;
  std::condition_variable finished_condition_variable;
  bool finished_with_success = false;

  TriggerProducer producer(
      task_runner,
      [&finished_with_success, &finished_mutex,
       &finished_condition_variable](bool success) {
        {
          std::unique_lock<std::mutex> finished_lock(finished_mutex);
          finished_with_success = success;
        }
        // Signal finished processing trigger
        finished_condition_variable.notify_one();
      },
      &triggers_to_activate);

  // Wait until task runner finished processing trigger
  {
    std::unique_lock<std::mutex> finished_lock(finished_mutex);
    finished_condition_variable.wait(finished_lock);
  }

  return finished_with_success;
}

void InitKmemActivityTrigger(base::TaskRunner* task_runner) {
  if (!PathExists(
          "/sys/kernel/debug/tracing/instances/mm_events/buffer_size_kb") &&
      !PathExists("/sys/kernel/tracing/instances/mm_events/buffer_size_kb")) {
    PERFETTO_PLOG("PERFETTO: mm_events trace instance not accessible");
    return;
  }
  SetPerCpuTraceBufferSizeKb();
  EnableMmTraceEvents();
  SetTracingOn();

  base::ScopedFile epoll_fd(epoll_create1(0));
  if (!epoll_fd) {
    PERFETTO_PLOG("Failed to create epoll_fd");
    return;
  }

  struct epoll_event event;
  size_t num_cpus = NumberOfCpus();
  std::vector<base::ScopedFile> trace_pipe_raw_fds;

  for (size_t cpu = 0; cpu < num_cpus; cpu++) {
    std::string trace_pipe_raw_path =
        "/sys/kernel/debug/tracing/instances/mm_events/per_cpu/cpu" +
        std::to_string(cpu) + "/trace_pipe_raw";
    trace_pipe_raw_fds.emplace_back(
        base::OpenFile(trace_pipe_raw_path, O_RDONLY));

    if (!trace_pipe_raw_fds.back()) {
      PERFETTO_PLOG("Failed to open %s", trace_pipe_raw_path.c_str());
      continue;
    }

    int fd = trace_pipe_raw_fds.back().get();
    event.events = EPOLLIN;
    event.data.fd = fd;
    if (epoll_ctl(epoll_fd.get(), EPOLL_CTL_ADD, fd, &event)) {
      PERFETTO_PLOG("Failed to add FD to epoll");
      return;
    }
  }

  for (;;) {
    ClearTraceBuffers();
    epoll_wait(epoll_fd.get(), &event, 1 /* maxevents */, -1 /* INFTIM */);
    if (!ActivateTrigger(task_runner)) {
      PERFETTO_LOG("Failed to activate %s trigger", kTriggerName);
    }
    std::this_thread::sleep_for(kSleepTime);
  }
}

}  // namespace kmem_activity
}  // namespace perfetto
