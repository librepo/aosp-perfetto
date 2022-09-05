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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_SYSCALLS_SYSCALL_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_SYSCALLS_SYSCALL_TRACKER_H_

#include <limits>
#include <tuple>

#include "perfetto/ext/base/flat_hash_map.h"

#include "perfetto/ext/base/string_view.h"
#include "src/kernel_utils/syscall_table.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

class SyscallTracker : public Destructible {
 public:
  SyscallTracker(const SyscallTracker&) = delete;
  SyscallTracker& operator=(const SyscallTracker&) = delete;
  ~SyscallTracker() override;
  static SyscallTracker* GetOrCreate(TraceProcessorContext* context) {
    if (!context->syscall_tracker) {
      context->syscall_tracker.reset(new SyscallTracker(context));
    }
    return static_cast<SyscallTracker*>(context->syscall_tracker.get());
  }

  void SetArchitecture(Architecture architecture);

  void Enter(int64_t ts, UniqueTid utid, uint32_t syscall_num) {
    StringId name = SyscallNumberToStringId(syscall_num);
    if (!name.is_null()) {
      TrackId track_id = context_->track_tracker->InternThreadTrack(utid);
      context_->slice_tracker->Begin(ts, track_id, kNullStringId /* cat */,
                                     name);

      if (name == sys_write_string_id_) {
        in_sys_write_.Insert(utid, ts);
      }
    }
  }

  void Exit(int64_t ts, UniqueTid utid, uint32_t syscall_num) {
    StringId name = SyscallNumberToStringId(syscall_num);
    if (!name.is_null()) {
      TrackId track_id = context_->track_tracker->InternThreadTrack(utid);

      if (name == sys_write_string_id_) {
        // TODO: need to make instant names different, to distinguish begin vs
        // end
        // TODO: weird that only orphaned sys_write ends are turned into
        // instants, would need to do something similar for other syscalls
        if (!in_sys_write_.Find(utid)) {
          context_->slice_tracker->Scoped(ts, track_id, kNullStringId, name, 0);
          return;
        }
        in_sys_write_.Erase(utid);
      }

      context_->slice_tracker->End(ts, track_id, kNullStringId /* cat */, name);
    }
  }

  // Resolves slice nesting issues when the sys_write is for an atrace slice on
  // android. See callsite for details.
  void MaybeTruncateOngoingWriteSlice(UniqueTid utid) {
    int64_t* ts_begin = in_sys_write_.Find(utid);
    if (!ts_begin)
      return;
    in_sys_write_.Erase(utid);

    // Turn into an instant. This is *unsafe* because something else (e.g.
    // kernel systrace) could've been nested under the slice we're
    // instantifying. We ignore this possibility.
    TrackId track_id = context_->track_tracker->InternThreadTrack(utid);
    context_->slice_tracker->End(*ts_begin, track_id, kNullStringId,
                                 sys_write_string_id_);
  }

 private:
  explicit SyscallTracker(TraceProcessorContext*);

  TraceProcessorContext* const context_;

  inline StringId SyscallNumberToStringId(uint32_t syscall_num) {
    if (syscall_num > kMaxSyscalls)
      return kNullStringId;
    StringId id = arch_syscall_to_string_id_[syscall_num];
    return id;
  }

  // This is table from platform specific syscall number directly to
  // the relevant StringId (this avoids having to always do two conversions).
  std::array<StringId, kMaxSyscalls> arch_syscall_to_string_id_{};
  StringId sys_write_string_id_ = std::numeric_limits<StringId>::max();

  base::FlatHashMap<UniqueTid, /*ts*/ int64_t> in_sys_write_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_SYSCALLS_SYSCALL_TRACKER_H_
