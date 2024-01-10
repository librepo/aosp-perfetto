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
 * Temp structure expressing a ptid's state. If a change in state appears, the
 * old state is archived (creates a row) and the new state assume the "current"
 * status.
 */
class State {
 public:
  int32_t pid_ = 0;

  int32_t ppid_ = 0;

  int32_t uid_ = 0;

  std::string name_;

  // When the state became active. Unlike `end_` this is bounded. If a thread
  // has no start time in the trace, it's first appearance time will be used.
  uint64_t start_ = 0;

  std::optional<uint64_t> end_;

  State(int32_t pid,
        int32_t ppid,
        int32_t uid,
        std::string name,
        uint64_t start)
      : pid_(pid),
        ppid_(ppid),
        uid_(uid),
        name_(std::move(name)),
        start_(start) {}
};

typedef std::unordered_map<int32_t, State> ActiveRows;
typedef std::vector<State> ClosedRows;

void TryPushState(const State& candidate,
                  ActiveRows* active,
                  ClosedRows* closed) {
  auto prev_state_it = active->find(candidate.pid_);

  // There was no candidate for `pid`.
  if (prev_state_it == active->end()) {
    active->emplace(candidate.pid_, candidate);
    return;
  }

  const State& prev_state = prev_state_it->second;

  // Same thread/process.
  if (candidate.ppid_ == prev_state.ppid_) {
    return;
  }

  // The `pid` is getting re-used.
  closed->push_back(prev_state);
  closed->back().end_ = candidate.start_;

  prev_state_it->second = candidate;
}

void TryClose(int32_t pid,
              uint64_t timestamp,
              ActiveRows* active,
              ClosedRows* closed) {
  auto prev_state_it = active->find(pid);

  // There was no candidate for `pid`.
  if (prev_state_it == active->end()) {
    return;
  }

  const State& prev_state = prev_state_it->second;

  closed->push_back(prev_state);
  closed->back().end_ = timestamp;

  active->erase(prev_state_it);
}

void ConsumeProcessTree(uint64_t timestamp,
                        const protos::gen::ProcessTree& tree,
                        ActiveRows* active,
                        ClosedRows* closed) {
  for (const auto& process : tree.processes()) {
    State state(process.pid(), process.ppid(), process.uid(),
                process.cmdline()[0], timestamp);
    TryPushState(state, active, closed);
  }

  for (const auto& thread : tree.threads()) {
    State state(thread.tid(), thread.tgid(), Timeline::Row::kUndefinedUid,
                thread.name(), timestamp);
    TryPushState(state, active, closed);
  }
}

void ConsumeFtraceBundles(uint64_t timestamp,
                          const protos::gen::FtraceEventBundle& bundle,
                          ActiveRows* active,
                          ClosedRows* closed) {
  for (const auto& event : bundle.event()) {
    if (event.has_task_newtask()) {
      const auto& new_task = event.task_newtask();
      // The pid in the new_task packet is the newly spawned task. The pid in
      // the ftrace packet is the task that spawned the new task. Unlike process
      // trees, the start timestamp must be set.
      auto ppid = static_cast<int32_t>(event.pid());
      State state(new_task.pid(), ppid, Timeline::Row::kUndefinedUid,
                  new_task.comm(), timestamp);
      TryPushState(state, active, closed);
    }

    if (event.has_sched_process_free()) {
      const auto& process_free = event.sched_process_free();
      TryClose(process_free.pid(), timestamp, active, closed);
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

  auto active = ActiveRows();
  auto closed = ClosedRows();

  for (const auto& packet : trace->packet()) {
    if (packet.has_process_tree()) {
      ConsumeProcessTree(packet.timestamp(), packet.process_tree(), &active,
                         &closed);
      continue;
    }

    if (packet.has_ftrace_events()) {
      ConsumeFtraceBundles(packet.timestamp(), packet.ftrace_events(), &active,
                           &closed);
      continue;
    }
  }

  // Merge active and inactive rows into one collection, converting them into
  // timeline rows (readonly and query-friendly structures).
  std::vector<Timeline::Row> rows;

  rows.emplace_back(0, 0, 0, "swapper", 0, std::nullopt);

  for (const auto& row : closed) {
    rows.emplace_back(row.pid_, row.ppid_, row.uid_, row.name_, row.start_,
                      row.end_);
  }

  for (const auto& row_pair : active) {
    const auto& row = row_pair.second;
    rows.emplace_back(row.pid_, row.ppid_, row.uid_, row.name_, row.start_,
                      row.end_);
  }

  context->timeline = std::make_unique<Timeline>(rows);

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
