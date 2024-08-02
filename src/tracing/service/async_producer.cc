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

#include "src/tracing/service/async_producer.h"

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/metatrace.h"
#include "perfetto/ext/tracing/core/commit_data_request.h"
#include "perfetto/ext/tracing/core/producer.h"
#include "perfetto/ext/tracing/core/shared_memory_abi.h"
#include "src/tracing/core/shared_memory_arbiter_impl.h"
#include "src/tracing/service/tracing_service_impl_v2.h"

namespace perfetto {

namespace {
int32_t EncodeCommitDataRequest(ProducerID, const CommitDataRequest&);
}  // namespace

AsyncProducer::AsyncProducer(
    base::AsyncHandle<TracingServiceImplV2> tracing_svc,
    Producer* producer_ipc,
    bool in_process,
    bool smb_scraping_enabled,
    std::unique_ptr<SharedMemory>,
    size_t /*smb_page_size*/
    )
    : producer_ipc_(producer_ipc),
      in_process_(in_process),
      smb_scraping_enabled_(smb_scraping_enabled),
      tracing_svc_(tracing_svc) {
  GetHandleToSelf().Send(M_Prd_OnConnect());

  base::ignore_result(shmem_size_hint_bytes_);
  base::ignore_result(shmem_page_size_hint_bytes_);
  base::ignore_result(smb_scraping_enabled_);
}

// This is called by the IPC layer on disconnection. The IPC layer owns the
// unique_ptr that keep this class alive and is destroyed when a socket
// disconnection is detected (graceful or ungraceful).
AsyncProducer::~AsyncProducer() {
  // This sends a M_SvcPrd_Disconnected to the `tracing_svc_`.
  Terminate(M_SvcPrd_Disconnected(GetHandleToSelf()));
  producer_ipc_->OnDisconnect();
}

// TODO note for daniele: this is copy/pasted from the existing method with the
// same name, with the only exception of the last part where instead we fill and
// send the M_SvcPrd_CommitData message.
// So I have a design dilemma at this point, and is all about the memcpy+Send.
// Ignore performance, I don't think it's a huge deal here (i care about 0copy
// on the writer side, not reader).
// What I like: if you look at this one class, this at this point does extremely
// little, it's all plumbing, there is minimal busines logic, as 90% of it lives
// in TracingService. This means we could make this one live on its own thread
// (!= service, and != consumer, so a third one) and make it real-time prio,
// which means we always free up SMB chunks at speed of light.
// What I don't like: there is a downside though: now we create an unbounded
// queue (which is the postTask underneath the Send()). So if a producer writes
// really a lot, and the service thread is slow, we end up buffering in memory
// (by having a lot of tasks queued) a lot of data, and that can be undesirable.
// If we wanted to avoid it (the copy, and the extra thread) I could solve it by
// wrapping the shmem in an object that can be passed via shared_ptr on each
// commit. It gets a bit more complicated but I reckon is doable.
// We could alternatively have a bounded blocking queue between here and the
// service, and keep the RT thread. Yous say, what do you gain? Well this would
// allow smaller SMB sizes on each process, at the cost of a bigger single
// buffer here (you can't have more than Ncores threads really writing data).
// Let's discuss more on this?
void AsyncProducer::CommitData(const CommitDataRequest& req_untrusted,
                               CommitDataCallback callback) {
  PERFETTO_DCHECK_THREAD(thread_checker_);

  if (metatrace::IsEnabled(metatrace::TAG_TRACE_SERVICE)) {
    PERFETTO_METATRACE_COUNTER(
        TAG_TRACE_SERVICE, TRACE_SERVICE_COMMIT_DATA,
        EncodeCommitDataRequest(attrs().id, req_untrusted));
  }

  if (!shared_memory_) {
    PERFETTO_DLOG(
        "Attempted to commit data before the shared memory was allocated.");
    return;
  }
  PERFETTO_DCHECK(shmem_abi_.is_valid());
  M_SvcPrd_CopyProducerPageIntoLogBuffer msg_commit(GetHandleToSelf());

  for (const auto& entry : req_untrusted.chunks_to_move()) {
    const uint32_t page_idx = entry.page();
    if (page_idx >= shmem_abi_.num_pages())
      continue;  // A buggy or malicious producer.

    SharedMemoryABI::Chunk chunk;
    bool commit_data_over_ipc = entry.has_data();
    if (PERFETTO_UNLIKELY(commit_data_over_ipc)) {
      // Chunk data is passed over the wire. Create a chunk using the serialized
      // protobuf message.
      const std::string& data = entry.data();
      if (data.size() > SharedMemoryABI::Chunk::kMaxSize) {
        PERFETTO_DFATAL("IPC data commit too large: %zu", data.size());
        continue;  // A malicious or buggy producer
      }
      // |data| is not altered, but we need to const_cast becasue Chunk data
      // members are non-const.
      // TODO this extra copy could be avoided now. But this is a less
      // interesting code path.
      chunk = SharedMemoryABI::MakeChunkFromSerializedData(
          reinterpret_cast<uint8_t*>(const_cast<char*>(data.data())),
          static_cast<uint16_t>(entry.data().size()),
          static_cast<uint8_t>(entry.chunk()));
    } else
      chunk = shmem_abi_.TryAcquireChunkForReading(page_idx, entry.chunk());
    if (!chunk.is_valid()) {
      PERFETTO_DLOG("Asked to move chunk %d:%d, but it's not complete",
                    entry.page(), entry.chunk());
      continue;
    }

    // TryAcquireChunkForReading() has load-acquire semantics. Once acquired,
    // the ABI contract expects the producer to not touch the chunk anymore
    // (until the service marks that as free). This is why all the reads below
    // are just memory_order_relaxed. Also, the code here assumes that all this
    // data can be malicious and just gives up if anything is malformed.
    BufferID buffer_id = static_cast<BufferID>(entry.target_buffer());
    const SharedMemoryABI::ChunkHeader& chunk_header = *chunk.header();
    WriterID writer_id = chunk_header.writer_id.load(std::memory_order_relaxed);
    ChunkID chunk_id = chunk_header.chunk_id.load(std::memory_order_relaxed);
    auto packets = chunk_header.packets.load(std::memory_order_relaxed);
    uint16_t num_fragments = packets.count;
    uint8_t chunk_flags = packets.flags;

    // TODO. Note for daniele. Yes we are making an extra copy here compared to
    // the past. see comment above.
    std::unique_ptr<CommitDataRequestBody> commit(
        new CommitDataRequestBody{attrs().id,
                                  attrs().client_identity,
                                  writer_id,
                                  chunk_id,
                                  buffer_id,
                                  num_fragments,
                                  chunk_flags,
                                  /*chunk_complete=*/true,
                                  0u,
                                  {}});
    static_assert(sizeof(commit->data) == SharedMemoryABI::kMaxPageSize);
    PERFETTO_CHECK(chunk.payload_size() <= sizeof(commit->data));
    memcpy(commit->data, chunk.payload_begin(), chunk.payload_size());
    msg_commit.commits.push_back(std::move(commit));

    if (!commit_data_over_ipc) {
      // This one has release-store semantics.
      shmem_abi_.ReleaseChunkAsFree(std::move(chunk));
    }
  }  // for(chunks_to_move)

  msg_commit.chunks_to_patch = req_untrusted.chunks_to_patch();
  tracing_svc_.Send(std::move(msg_commit));

  if (req_untrusted.flush_request_id()) {
    tracing_svc_.Send(M_SvcPrd_NotifyFlushDoneForProducer(
        GetHandleToSelf(), FlushRequestID(req_untrusted.flush_request_id())));
  }

  // Keep this invocation last. ProducerIPCService::CommitData() relies on this
  // callback being invoked within the same callstack and not posted. If this
  // changes, the code there needs to be changed accordingly.
  // TODO check the semantics of this. DO we need to wait that the service has
  // actually acted on the `msg_commit` ?
  if (callback)
    callback();
}

void AsyncProducer::SetupSharedMemory(
    std::unique_ptr<SharedMemory> shared_memory,
    size_t page_size_bytes,
    bool provided_by_producer) {
  PERFETTO_DCHECK(!shared_memory_ && !shmem_abi_.is_valid());
  PERFETTO_DCHECK(page_size_bytes % 1024 == 0);

  shared_memory_ = std::move(shared_memory);
  shared_buffer_page_size_kb_ = page_size_bytes / 1024;
  is_shmem_provided_by_producer_ = provided_by_producer;

  shmem_abi_.Initialize(reinterpret_cast<uint8_t*>(shared_memory_->start()),
                        shared_memory_->size(),
                        shared_buffer_page_size_kb() * 1024,
                        SharedMemoryABI::ShmemMode::kDefault);
  if (in_process_) {
    inproc_shmem_arbiter_.reset(new SharedMemoryArbiterImpl(
        shared_memory_->start(), shared_memory_->size(),
        SharedMemoryABI::ShmemMode::kDefault,
        shared_buffer_page_size_kb_ * 1024, this, task_runner()));
    inproc_shmem_arbiter_->SetDirectSMBPatchingSupportedByService();
  }

  // TODO sort this out. Realisticlaly we need to send a message to the svc
  // with our memory estimate, so the service can add up the tracing buffers
  // and update the guardrails.
  // service_->UpdateMemoryGuardrail();

  producer_ipc_->OnTracingSetup();
}

// ----------------------------------------------------------------------------
// Note for Daniele: the stuff below is just uneventful boring plumbing.

void AsyncProducer::On(M_Prd_OnConnect) {
  producer_ipc_->OnConnect();
}

void AsyncProducer::On(M_Prd_SetupDataSource msg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  // TODO check where to do the allowed_target_buffers_ bookkeeping
  // allowed_target_buffers_.insert(static_cast<BufferID>(config.target_buffer()));
  producer_ipc_->SetupDataSource(msg.ds_id, std::move(msg.ds_config));
}

void AsyncProducer::On(M_Prd_StartDataSource msg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  producer_ipc_->StartDataSource(msg.ds_id, std::move(msg.ds_config));
}

void AsyncProducer::On(M_Prd_StopDataSource msg) {
  // TODO(primiano): When we'll support tearing down the SMB, at this point we
  // should send the Producer a TearDownTracing if all its data sources have
  // been disabled (see b/77532839 and aosp/655179 PS1).
  PERFETTO_DCHECK_THREAD(thread_checker_);

  if (msg.ack_timeout_ms > 0) {
    auto it_ins = pending_stop_acks_.emplace(msg.ds_id, std::move(msg.reply));
    PERFETTO_DCHECK(it_ins.second);
    PostDelayedTask(
        [this, ds_id = msg.ds_id] {
          ResolvePendingStop(ds_id, /*acked=*/false);
        },
        msg.ack_timeout_ms);
  } else {
    msg.reply.Send(M_Prd_StopDataSource_Ack());
  }
  producer_ipc_->StopDataSource(msg.ds_id);
}

void AsyncProducer::On(M_Prd_ClearIncrementalState msg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  producer_ipc_->ClearIncrementalState(msg.ds_ids.data(), msg.ds_ids.size());
}

void AsyncProducer::RegisterDataSource(const DataSourceDescriptor& dsd) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  tracing_svc_.Send(M_SvcPrd_RegisterDataSource(GetHandleToSelf(), dsd));
}

void AsyncProducer::UpdateDataSource(const DataSourceDescriptor& dsd) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  tracing_svc_.Send(M_SvcPrd_UpdateDataSource(GetHandleToSelf(), dsd));
}

void AsyncProducer::UnregisterDataSource(const std::string& name) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  tracing_svc_.Send(M_SvcPrd_UnregisterDataSource(GetHandleToSelf(), name));
}

void AsyncProducer::RegisterTraceWriter(uint32_t writer_id,
                                        uint32_t target_buffer) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  writers_[static_cast<WriterID>(writer_id)] =
      static_cast<BufferID>(target_buffer);
}

void AsyncProducer::UnregisterTraceWriter(uint32_t writer_id) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  writers_.erase(static_cast<WriterID>(writer_id));
}

std::unique_ptr<TraceWriter> AsyncProducer::CreateTraceWriter(
    BufferID buf_id,
    BufferExhaustedPolicy buffer_exhausted_policy) {
  PERFETTO_DCHECK(MaybeSharedMemoryArbiter());
  return MaybeSharedMemoryArbiter()->CreateTraceWriter(buf_id,
                                                       buffer_exhausted_policy);
}

SharedMemoryArbiter* AsyncProducer::MaybeSharedMemoryArbiter() {
  if (!inproc_shmem_arbiter_) {
    PERFETTO_FATAL(
        "The in-process SharedMemoryArbiter can only be used when "
        "CreateProducer has been called with in_process=true and after tracing "
        "has started.");
  }

  PERFETTO_DCHECK(in_process_);
  return inproc_shmem_arbiter_.get();
}

bool AsyncProducer::IsShmemProvidedByProducer() const {
  return is_shmem_provided_by_producer_;
}

void AsyncProducer::NotifyFlushComplete(FlushRequestID id) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  PERFETTO_DCHECK(MaybeSharedMemoryArbiter());
  return MaybeSharedMemoryArbiter()->NotifyFlushComplete(id);
}

void AsyncProducer::NotifyDataSourceStarted(DataSourceInstanceID) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  // ResolvePendingStart(id, /*acked=*/true); // TODO
}

void AsyncProducer::NotifyDataSourceStopped(DataSourceInstanceID id) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  ResolvePendingStop(id, /*acked=*/true);
}

void AsyncProducer::ResolvePendingStop(DataSourceInstanceID id, bool acked) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  auto it = pending_stop_acks_.find(id);
  if (it != pending_stop_acks_.end()) {
    if (acked) {
      it->second.Send(M_Prd_StopDataSource_Ack());
    } else {
      it->second.Send(base::M_SenderTerminated());
    }
    pending_stop_acks_.erase(it);
  }
}

void AsyncProducer::ActivateTriggers(const std::vector<std::string>& triggers) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  tracing_svc_.Send(M_SvcPrd_ActivateTriggers(GetHandleToSelf(), triggers));
}

void AsyncProducer::Sync(std::function<void()> callback) {
  // TODO: this is not quite right, as assume that our task runner and the
  // service task runner are the same, which might change in future. Here we
  // need to plumb a pair of msgs to/from the service and run the callback on
  // reply (stashing the pending callbacks locally in a queue). I just need to
  // spend a little bit of time to double-check out which semantics Sync gives
  // I believe this has to do with linearization with commits, patches and DS
  // registrations (test use to make sure that the service has seen those).
  task_runner()->PostTask(callback);
}

SharedMemory* AsyncProducer::shared_memory() const {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  return shared_memory_.get();
}

size_t AsyncProducer::shared_buffer_page_size_kb() const {
  return shared_buffer_page_size_kb_;
}

void AsyncProducer::Disconnect() {}

AsyncProducerAttrs::~AsyncProducerAttrs() = default;

namespace {
// Partially encodes a CommitDataRequest in an int32 for the purposes of
// metatracing. Note that it encodes only the bottom 10 bits of the producer id
// (which is technically 16 bits wide).
//
// Format (by bit range):
// [   31 ][         30 ][             29:20 ][            19:10 ][        9:0]
// [unused][has flush id][num chunks to patch][num chunks to move][producer id]
int32_t EncodeCommitDataRequest(ProducerID producer_id,
                                const CommitDataRequest& req_untrusted) {
  uint32_t cmov = static_cast<uint32_t>(req_untrusted.chunks_to_move_size());
  uint32_t cpatch = static_cast<uint32_t>(req_untrusted.chunks_to_patch_size());
  uint32_t has_flush_id = req_untrusted.flush_request_id() != 0;

  uint32_t mask = (1 << 10) - 1;
  uint32_t acc = 0;
  acc |= has_flush_id << 30;
  acc |= (cpatch & mask) << 20;
  acc |= (cmov & mask) << 10;
  acc |= (producer_id & mask);
  return static_cast<int32_t>(acc);
}
}  // namespace

}  // namespace perfetto
