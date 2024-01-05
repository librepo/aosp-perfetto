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

#include "primitive.h"

#include <unordered_map>
#include <vector>

#include "../../framework/context.h"
#include "../../framework/primitive.h"
#include "perfetto/base/status.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/ftrace/sched.gen.h"
#include "protos/perfetto/trace/ftrace/task.gen.h"
#include "protos/perfetto/trace/ps/process_tree.gen.h"
#include "protos/perfetto/trace/trace.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"

namespace perfetto::trace_redaction {
namespace {

/**
 * Temp structure for building rows. See `Timeline::Row` for field
 * documentation.
 */
class MutableRow {
 public:
  int32_t pid_;

  int32_t ppid_;

  std::optional<uint64_t> start_;

  std::optional<uint64_t> end_;

  MutableRow() : pid_(0), ppid_(0), start_(std::nullopt), end_(std::nullopt) {}

  MutableRow(int32_t pid, int32_t ppid)
      : pid_(pid), ppid_(ppid), start_(std::nullopt), end_(std::nullopt) {}

  MutableRow(int32_t pid,
             int32_t ppid,
             std::optional<uint64_t> start,
             std::optional<uint64_t> end)
      : pid_(pid), ppid_(ppid), start_(start), end_(end) {}
};

typedef std::unordered_map<int32_t, MutableRow> ActiveRows;
typedef std::vector<MutableRow> ClosedRows;

// The number of threads is unknown, but 2048 is a 'good enough' guess. Most
// threads will be running, so 'closed rows' is small in comparison.
constexpr size_t kInitialActiveRows = 2048;
constexpr size_t kInitialClosedRows = 256;

void ConsumeProcessTree(const protos::gen::ProcessTree& tree,
                        ActiveRows* active_rows) {
  for (const auto& process : tree.processes()) {
    // A process can appear across multiple process tress. Ignore duplicates.
    MutableRow row(process.pid(), process.ppid());
    active_rows->try_emplace(row.pid_, row);
  }

  for (const auto& thread : tree.threads()) {
    // A thread can appear across multiple process tress. Ignore duplicates.
    MutableRow row(thread.tid(), thread.tgid());
    active_rows->try_emplace(row.pid_, row);
  }
}

void ConsumeNewTask(const protos::gen::FtraceEvent& event,
                    const protos::gen::TaskNewtaskFtraceEvent& new_task,
                    ActiveRows* active_rows) {
  // The pid in the new_task packet is the newly spawned task. The pid in the
  // ftrace packet is the task that spawned the new task. Unlike process
  // trees, the start timestamp must be set.
  auto ppid = static_cast<int32_t>(event.pid());

  // A process can appear across multiple process tress. Ignore duplicates.
  MutableRow row(new_task.pid(), ppid, event.timestamp(), std::nullopt);
  active_rows->try_emplace(row.pid_, row);
}

void ConsumeProcessFree(const protos::gen::FtraceEvent& event,
                        const protos::gen::SchedProcessFreeFtraceEvent& free,
                        ActiveRows* active_rows,
                        ClosedRows* closed_rows) {
  auto row_it = active_rows->find(free.pid());

  // A process should have been been declared as "new" or "running" before
  // freed, but ti avoid information slipping through, create a task that
  // appears to have been running the whole time up until now.
  if (row_it == active_rows->end()) {
    closed_rows->emplace_back(free.pid(), 0, std::nullopt, event.timestamp());
  } else {
    closed_rows->push_back(row_it->second);
    active_rows->erase(row_it);
  }
}

void ConsumeFtraceBundles(const protos::gen::FtraceEventBundle& bundle,
                          ActiveRows* active_rows,
                          ClosedRows* closed_rows) {
  for (const auto& event : bundle.event()) {
    if (event.has_task_newtask()) {
      ConsumeNewTask(event, event.task_newtask(), active_rows);
    }

    if (event.has_sched_process_free()) {
      ConsumeProcessFree(event, event.sched_process_free(), active_rows,
                         closed_rows);
    }
  }
}

}  // namespace

base::Status BuildTimeline(Context* context, protos::gen::Trace* trace) {
  // This primitive populates the timeline. If another primitive has already
  // populated the timeline, then the primitive order is invalid.
  if (context->timeline != nullptr) {
    return base::ErrStatus("Unexpected component: context.timeline");
  }

  auto active_rows = ActiveRows(kInitialActiveRows);
  auto closed_rows = ClosedRows(kInitialClosedRows);

  for (const auto& packet : trace->packet()) {
    if (packet.has_process_tree()) {
      ConsumeProcessTree(packet.process_tree(), &active_rows);
      continue;
    }

    if (packet.has_ftrace_events()) {
      ConsumeFtraceBundles(packet.ftrace_events(), &active_rows, &closed_rows);
      continue;
    }
  }

  // Merge active and inactive rows into one collection, converting them into
  // timeline rows (readonly and query-friendly structures).
  std::vector<Timeline::Row> rows;

  for (const auto& row : closed_rows) {
    rows.emplace_back(row.pid_, row.ppid_, row.start_, row.end_);
  }

  for (const auto& row_pair : active_rows) {
    const auto& row = row_pair.second;
    rows.emplace_back(row.pid_, row.ppid_, row.start_, row.end_);
  }

  context->timeline = std::make_unique<Timeline>(rows);

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
