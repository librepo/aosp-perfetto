/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include "src/trace_processor/cloud/assigner_impl.h"

#include <string>
#include <vector>

namespace perfetto::trace_processor::cloud {

std::unique_ptr<TraceAssigner> TraceAssigner::CreateInstance(
    std::vector<Worker*> workers) {
  return std::make_unique<TraceAssignerImpl>(std::move(workers));
}

TraceAssignerImpl::TraceAssignerImpl(std::vector<Worker*> workers)
    : workers_(std::move(workers)) {}

std::string TraceAssignerImpl::GetWorkerForTrace(const std::string& trace) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  Assignment* assignment = assignments_.Find(trace);
  PERFETTO_CHECK(assignment);
  PERFETTO_CHECK(assignment->worker);
  return assignment->worker->worker_id();
}

void TraceAssignerImpl::IncrementTraceRefcount(
    const std::vector<std::string>& traces) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  for (const auto& trace : traces) {
    Assignment& assignment = assignments_[trace];
    if (!assignment.worker) {
      PERFETTO_CHECK(assignment.refcount == 0);
      assignment.worker = workers_[worker_counter_++ % workers_.size()];
    }
    assignment.refcount++;
  }
}

void TraceAssignerImpl::DecrementTraceRefcount(
    const std::vector<std::string>& traces) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  for (const auto& trace : traces) {
    Assignment& assignment = assignments_[trace];
    PERFETTO_CHECK(assignment.worker);
    PERFETTO_CHECK(assignment.refcount > 0);
    if (--assignment.refcount == 0) {
      assignments_.Erase(trace);
    }
  }
}

}  // namespace perfetto::trace_processor::cloud
