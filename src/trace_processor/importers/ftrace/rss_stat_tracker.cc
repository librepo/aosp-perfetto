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

#include "src/trace_processor/importers/ftrace/rss_stat_tracker.h"

#include "src/trace_processor/event_tracker.h"
#include "src/trace_processor/process_tracker.h"
#include "src/trace_processor/trace_processor_context.h"

#include "protos/perfetto/trace/ftrace/kmem.pbzero.h"

namespace perfetto {
namespace trace_processor {

RssStatTracker::RssStatTracker(TraceProcessorContext* context)
    : context_(context) {
  rss_members_.emplace_back(context->storage->InternString("mem.rss.file"));
  rss_members_.emplace_back(context->storage->InternString("mem.rss.anon"));
  rss_members_.emplace_back(context->storage->InternString("mem.swap"));
  rss_members_.emplace_back(context->storage->InternString("mem.rss.shmem"));
  rss_members_.emplace_back(
      context->storage->InternString("mem.rss.unknown"));  // Keep this last.
}

void RssStatTracker::ParseRssStat(int64_t ts, uint32_t pid, ConstBytes blob) {
  protos::pbzero::RssStatFtraceEvent::Decoder rss(blob.data, blob.size);
  const auto kRssStatUnknown = static_cast<uint32_t>(rss_members_.size()) - 1;
  auto member = static_cast<uint32_t>(rss.member());
  int64_t size = rss.size();
  if (member >= rss_members_.size()) {
    context_->storage->IncrementStats(stats::rss_stat_unknown_keys);
    member = kRssStatUnknown;
  }

  if (size < 0) {
    context_->storage->IncrementStats(stats::rss_stat_negative_size);
    return;
  }

  base::Optional<UniqueTid> utid;
  if (rss.has_mm_id()) {
    PERFETTO_DCHECK(rss.has_curr());
    utid = FindUtidForMmId(rss.mm_id(), rss.curr(), pid);
  } else {
    utid = context_->process_tracker->GetOrCreateThread(pid);
  }

  if (utid) {
    context_->event_tracker->PushProcessCounterForThread(
        ts, size, rss_members_[member], *utid);
  } else {
    context_->storage->IncrementStats(stats::rss_stat_unknown_thread_for_mm_id);
  }
}

void RssStatTracker::OnVmVforkClone(UniqueTid parent) {
  using ValueType = decltype(mm_id_to_thead_)::value_type;

  // This code assumes that a multithreaded process is not vm vfork cloning (as
  // that process would be quite badly behaved). If we find that this happens in
  // practice down the line, we should change this code to update the state of
  // any threads also sharing the process of this utid.
  auto fn = [parent](const ValueType& v) { return v.second.utid == parent; };
  auto it = std::find_if(mm_id_to_thead_.begin(), mm_id_to_thead_.end(), fn);
  if (it == mm_id_to_thead_.end())
    return;

  it->second.in_vm_vfork_clone = true;
}

base::Optional<UniqueTid> RssStatTracker::FindUtidForMmId(int64_t mm_id,
                                                          bool is_curr,
                                                          uint32_t pid) {
  auto it = mm_id_to_thead_.find(mm_id);

  // If |is_curr| is false, this means |pid| is changing the mm of another
  // process. Lookup the thread last modifying this mm struct to find whose mm
  // struct is actually being changed.
  if (!is_curr) {
    return it == mm_id_to_thead_.end() ? base::nullopt
                                       : base::make_optional(it->second.utid);
  }

  // If |is_curr| is true, that means the |pid| is changing its own mm struct.
  // However, since in Linux, mm structs can be shared between processes in
  // some cases, this codepath is more subtle than it appears.
  //
  // Processes can share mm structs for example when forking with CLONE_VM
  // and CLONE_VFORK set. In this case, the child process would emit rss
  // stat events with |is_curr| set to true even though this mm will not
  // belong to them for long.
  //
  // To deal with this situation, we plumb through fork events when these flags
  // are set to prevent overwriting the stored utid. That means we keep storing
  // the utid of the parent process and return that utid even though |is_curr|
  // is true for the child process.

  UniqueTid utid = context_->process_tracker->GetOrCreateThread(pid);

  // If we haven't seen this mm_id before, just store a link between this mm
  // id and the thread and return the utid.
  if (it == mm_id_to_thead_.end()) {
    mm_id_to_thead_.emplace(mm_id, ThreadState{utid, false});
    return utid;
  }

  // If the utid matches the one in the state, we can't be in the middle of
  // a vm vfork clone (as that would have suspended ourselves) so reset the flag
  // and return.
  ThreadState* state = &it->second;
  if (state->utid == utid) {
    state->in_vm_vfork_clone = false;
    return utid;
  }

  // If we're not in the middle of a vm vfork clone, it's always safe to
  // overwrite the state with the current thread.
  if (!state->in_vm_vfork_clone) {
    state->utid = utid;
    return utid;
  }

  // If we've got to this point, we are in the middle of a vm vfork clone,
  // is_curr is true and the state's utid doesn't match the event's utid. This
  // likely means that the vforked child process is emitting an event for its
  // parent's mm.

  // Sanity check that the process in the state is alive. If it's not alive,
  // that would mean that the process died in the middle of a vm vfork clone
  // which would be highly unexpected.
  if (!context_->process_tracker->IsThreadAlive(state->utid)) {
    state->utid = utid;
    context_->storage->IncrementStats(stats::rss_stat_process_dead_in_vmfork);
    return utid;
  }

  // Return the state's utid as this is the child vmfork process emitting an
  // event on behalf of its parent.
  return state->utid;
}

}  // namespace trace_processor
}  // namespace perfetto
