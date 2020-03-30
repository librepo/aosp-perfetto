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

#include "src/trace_processor/importers/ftrace/binder_tracker.h"
#include "src/trace_processor/process_tracker.h"
#include "src/trace_processor/slice_tracker.h"
#include "src/trace_processor/trace_processor_context.h"
#include "src/trace_processor/track_tracker.h"

#include "perfetto/base/compiler.h"

namespace perfetto {
namespace trace_processor {

  namespace {
    // constexpr int TF_ONE_WAY = 0x01;
    // constexpr int TF_ROOT_OBJECT = 0x04;
    // constexpr int TF_STATUS_CODE = 0x08;
    // constexpr int TF_ACCEPT_FDS = 0x10;
    // constexpr int NO_FLAGS = 0;
  }

BinderTracker::BinderTracker(TraceProcessorContext* context)
    : context_(context),
      binder_category_id_(context->storage->InternString("binder")),
      lock_waiting_id_(context->storage->InternString("binder lock waiting")),
      lock_held_id_(context->storage->InternString("binder lock held")) {}

BinderTracker::~BinderTracker() = default;

void BinderTracker::Transaction(int64_t ts,
                                uint32_t tid,
                                uint32_t dest_tgid,
                                uint32_t dest_tid,
                                boolean_t is_reply,
                                uint32_t flags) {
  PERFETTO_LOG("binder transaction");
  if (dest_tid == 0)
    return;

  UniqueTid src_utid = context_->process_tracker->GetOrCreateThread(tid);
  UniqueTid dest_utid = context_->process_tracker->GetOrCreateThread(dest_tid);
  
  // Check if there has previously been a transaction received for the dest_utid.
  // In that case our current transaction is either a reply/response or a recursive
  // transaction.
  // START PRIOR RECEIVE
  // is it a reply? if yes
  // End a "binder reply" slice. 
  // start_ts = recv_ts and dur = current_ts-recv_ts
  // Store that this transaction is a sync transaction needing completion.

  // if it is not a reply then it's a recursive call or some other call.
  // Start a "binder transaction" slice. If we don't expect a reply it should
  // instead be called "binder transaction async" slice (with tiny duration?).
  // start_ts = recv_ts and dur = current_ts-recv_ts.
  // Store that it is a recursive sync transaction needing completion.
  // Add to transactions waiting for recv.
  // END PRIOR RECIEVE

  // Check for recursive transactions needing completion. We will now
  // either complete the entire transaction, OR do more recursive calls.
  // START RECURSIVE TRANSACTIONS
  // is it a reply?
  // End slice "binder reply"
  // Store that this transaction is a sync transaction needing completion.
  // If it is recursing with the same origin, remove from recursive
  // transactions needing completion.

  // if it is not a reply
  // This transaction is more recursive calls.
  // This is a nested call within an already started transaction,
  // it can either be a async or a normal sync transaction.
  // Start a "binder transaction" slice (or a "binder transaction async" slice)
  // Add to transactions waiting for recv.
  // END RECURSIVE TRANSACTIONS

  // If there is no prior recieve or recursive transactions waiting then it
  // is the start of a new transaction.
  // Start a "binder transaction" slice (or a "binder transaction async" slice)
  // Add to transactions waiting for recv.

  base::ignore_result(dest_tgid);
  base::ignore_result(ts);
    base::ignore_result(src_utid);
  base::ignore_result(dest_utid);
    base::ignore_result(is_reply);
  base::ignore_result(flags);


}

void BinderTracker::Lock(int64_t ts, uint32_t dest_pid) {
  PERFETTO_LOG("binder lock");

  UniqueTid dest_utid = context_->process_tracker->GetOrCreateThread(dest_pid);
  // UniqueTid dest_upid =
  // context_->process_tracker->GetOrCreateProcess(dest_tgid);
  //
  attemptLock_.insert(dest_utid);

  TrackId track_id = context_->track_tracker->InternThreadTrack(dest_utid);
  // TODO Add args
  context_->slice_tracker->Begin(ts, track_id, binder_category_id_, lock_waiting_id_);
}

void BinderTracker::Locked(int64_t ts, uint32_t pid) {
  PERFETTO_LOG("binder locked");
  UniqueTid dest_utid = context_->process_tracker->GetOrCreateThread(pid);

  if (attemptLock_.count(dest_utid) == 0){
    return;
  }
  attemptLock_.erase(dest_utid);

  TrackId track_id = context_->track_tracker->InternThreadTrack(dest_utid);
  context_->slice_tracker->End(ts, track_id, binder_category_id_, lock_waiting_id_);

  lockAcquired_.insert(dest_utid);
  // TODO add args
  context_->slice_tracker->Begin(ts, track_id, binder_category_id_, lock_held_id_);
}

void BinderTracker::Unlock(int64_t ts, uint32_t pid) {
  PERFETTO_LOG("binder unlock");

  UniqueTid dest_utid = context_->process_tracker->GetOrCreateThread(pid);

  if (lockAcquired_.count(dest_utid) == 0){
    return;
  }
  lockAcquired_.erase(dest_utid);

  TrackId track_id = context_->track_tracker->InternThreadTrack(dest_utid);
  context_->slice_tracker->End(ts, track_id, binder_category_id_, lock_held_id_);
}

void BinderTracker::TransactionReceived(int64_t ts, uint32_t pid) {
  PERFETTO_LOG("binder recieved");
  // is the received completing a sync transaction? If yes
  // end "binder transaction" or "binder reply"(?) slice.

  // is there a transaction waiting for recv?
  // if yes
  // does that transaction expect a reply?
  // if it does not, then it is an async transaction.
  // end "binder transaction async" slice

  // if it does expect a reply then set up prior recieve
  // so we know on the next transaction call that we already have a recv.

  base::ignore_result(ts);
  base::ignore_result(pid);
}

void BinderTracker::TransactionAllocBuf(int64_t ts, uint32_t pid, uint64_t data_size, uint64_t offsets_size) {
  PERFETTO_LOG("binder trans alloc");
  // Get the latest transaction waiting for recieved and add data size and
  // offsets size args.


  base::ignore_result(ts);
  base::ignore_result(pid);
  base::ignore_result(data_size);
  base::ignore_result(offsets_size);
}

}  // namespace trace_processor
}  // namespace perfetto
