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

#include "src/tracing/service/tracing_service_impl_v2.h"

#include "perfetto/base/logging.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/version.h"
#include "src/tracing/service/async_consumer.h"
#include "src/tracing/service/async_producer.h"
#include "src/tracing/service/async_tracing_session.h"

#include "protos/perfetto/common/tracing_service_state.gen.h"
#include "protos/perfetto/config/trace_config.gen.h"

namespace perfetto {

// TODO: i'm fwd declaring these boring functions to make the WIP cl easier to
// read by pushing them at the end. Not planning to do this in final code.
namespace {
std::tuple<size_t, size_t> EnsureValidShmSizes(size_t, size_t);
bool IsCloneAllowed(uid_t cloner_uid, uid_t session_uid, int bugreport_score);
}  // namespace

TracingServiceImplV2::TracingServiceImplV2(
    std::unique_ptr<SharedMemory::Factory> /*shm_factory*/,
    base::TaskRunner* task_runner,
    InitOpts /*init_opts*/)
    : task_runner_(task_runner) {}

TracingServiceImplV2::~TracingServiceImplV2() = default;

std::unique_ptr<TracingService::ProducerEndpoint>
TracingServiceImplV2::ConnectProducer(Producer* producer,
                                      const ClientIdentity& client_identity,
                                      const std::string& producer_name,
                                      size_t shared_memory_size_hint_bytes,
                                      bool in_process,
                                      ProducerSMBScrapingMode smb_scraping_mode,
                                      size_t shared_memory_page_size_hint_bytes,
                                      std::unique_ptr<SharedMemory> shm,
                                      const std::string& sdk_version) {
  base::ignore_result(shared_memory_size_hint_bytes);
  base::ignore_result(shared_memory_page_size_hint_bytes);
  base::ignore_result(shm);

  // TODO uncomment this, didn't port lockdown_mode yet.
  // auto uid = client_identity.uid();
  // if (lockdown_mode_ && uid != base::GetCurrentUserId()) {
  //   PERFETTO_DLOG("Lockdown mode. Rejecting producer with UID %ld",
  //                 static_cast<unsigned long>(uid));
  //   return nullptr;
  // }

  if (producers_.size() >= kMaxProducerID) {
    PERFETTO_DFATAL("Too many producers.");
    return nullptr;
  }

  // TODO. Note for daniele: So we need an ID because TraceBuffer uses it to key
  // chunks internally. Other than this use case, we don't use the ProducerID
  // anywhere else and we just use the AsyncHandle<Producer> elsewhere.
  // In fact it seems we don't even need AsyncProducer to know its own ID for
  // anything other than logging. we can keep the lookup map from handle > id
  // local to us here.
  const ProducerID id =
      ProducerID(++last_producer_id_);  // TODO DNS GetNextProducerID();
  bool smb_scraping_enabled = false;    // TODO smb_scraping_enabled_;
  switch (smb_scraping_mode) {
    case ProducerSMBScrapingMode::kDefault:
      break;
    case ProducerSMBScrapingMode::kEnabled:
      smb_scraping_enabled = true;
      break;
    case ProducerSMBScrapingMode::kDisabled:
      smb_scraping_enabled = false;
      break;
  }

  size_t page_size = 0;
  if (shm) {
    // The producer supplied an SMB. This is used only by Chrome; in the most
    // common cases the SMB is created by the service and passed via
    // OnTracingSetup(). Verify that it is correctly sized before we attempt to
    // use it. The transport layer has to verify the integrity of the SMB (e.g.
    // ensure that the producer can't resize if after the fact).
    size_t shm_size;
    std::tie(shm_size, page_size) =
        EnsureValidShmSizes(shm->size(), shared_memory_page_size_hint_bytes);
    if (shm_size == shm->size() && page_size == shared_memory_size_hint_bytes) {
      PERFETTO_DLOG(
          "Adopting producer-provided SMB of %zu kB for producer \"%s\"",
          shm_size / 1024, producer_name.c_str());
      // endpoint->SetupSharedMemory(std::move(shm), page_size,
      //                             /*provided_by_producer=*/true);
    } else {
      PERFETTO_LOG(
          "Discarding incorrectly sized producer-provided SMB for producer "
          "\"%s\", falling back to service-provided SMB. Requested sizes: %zu "
          "B total, %zu B page size; suggested corrected sizes: %zu B total, "
          "%zu B page size",
          producer_name.c_str(), shm->size(),
          shared_memory_page_size_hint_bytes, shm_size, page_size);
      shm.reset();
    }
  }  // if (shm)

  auto attrs = std::make_shared<AsyncProducerAttrs>(id, client_identity,
                                                    producer_name, sdk_version);
  std::unique_ptr<AsyncProducer> endpoint(
      new AsyncProducer(GetHandleToSelf(), producer, in_process,
                        smb_scraping_enabled, std::move(shm), page_size));

  // The lifecycle of the AsyncProducer is owned by the IPC layer, which gets
  // the unique_ptr that we return here. For this reason we use AttachToExisting
  // rather than CreateNew.
  base::AsyncHandle<AsyncProducer> handle = AsyncProducer::AttachToExisting(
      task_runner_, endpoint.get(), std::move(attrs));

  // This will cause a M_SvcPrd_Disconnected to be sent to us when the
  // AsyncProducer hits its dtor, which then calls Terminate(disconnected_msg).
  handle.SendTerminationResultTo(GetHandleToSelf());

  auto it_and_inserted = producers_.insert({std::move(handle), id});
  PERFETTO_CHECK(it_and_inserted.second);

  return endpoint;
}

// This message is sent by AsyncProducer when its destroyed. The dtor is
// triggered by the IPC system, which owns the unique_ptr<> to it, which
// destroys it when a disconnection is detected.
// TODO. I think that on disonnect the producer should send over (a copy of, or
// std::move) its smb. Otherwise how do we do scraping? By the time we get this,
// AsyncProducer is destroyed, and with it the SMB.
void TracingServiceImplV2::On(M_SvcPrd_Disconnected msg) {
  base::AsyncHandle<AsyncProducer>& producer = msg.producer;
  auto it = producers_.find(producer);
  PERFETTO_CHECK(it != producers_.end());
  const ProducerID id = it->second;
  PERFETTO_DLOG("Producer %" PRIu16 " disconnected", id);

  // Scrape remaining chunks for this producer to ensure we don't lose data.
  for (TracingSessionAsyncState& ts : sessions_) {
    if (ts.producers.count(producer)) {
      // TODO this requires some more thinking due to the comment above
      ts.session.Send(M_Session_ScrapeBuffers(producer));
      ts.producers.erase(producer);
    }
  }

  for (auto it = data_sources_.begin(); it != data_sources_.end();) {
    auto next = it;
    next++;
    if (it->second.producer == producer)
      UnregisterDataSource(producer, it->second.descriptor.name());
    it = next;
  }

  producers_.erase(producer);

  // TODO fix this later.
  // UpdateMemoryGuardrail();
}

// This function does two things:
// - Does security checks (i.e. checks the producer is allowed into that buf).
// - Routes the request to the TracingSession, which is the one that actually
//   owns the TraceBuffer(s).
void TracingServiceImplV2::On(M_SvcPrd_CopyProducerPageIntoLogBuffer msg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  // if (!producer) {
  //   PERFETTO_DFATAL("Producer not found.");
  //   chunks_discarded_++;
  //   return;
  // }

  // TODO this requires a little bit of shenanigans which i'm not going to do
  // right now for laziness, as they are boring. Essentially here we have 1 msg
  // that contains N commits, each with a buffer id. Each commit could refer to
  // the same TracingSessions, or to T <= N TracingSessions. So here we need to
  // take the one `msg` and split it into T messages, each containing the commit
  // object for the buffer it owns, and do a Send() to each.

  // Something like:
  std::map<base::AsyncHandle<AsyncTracingSession>,
           M_SvcPrd_CopyProducerPageIntoLogBuffer>
      dst_msgs;
  for (auto& commit : msg.commits) {
    base::ignore_result(commit);
    // auto session_handle = FindSessionForBuffer(commit->buffer_id);
    // dst_msgs[session_handle].commits.push_back(std::move(commit));
  }

  for (auto& [session, commit] : dst_msgs) {
    // This one will do the actually buf.CopyChunkUntrusted.
    base::ignore_result(session);
    base::ignore_result(commit);
    // session.Send(std::move(commit));
  }

  // Verify that the producer is actually allowed to write into the target
  // buffer specified in the request. This prevents a malicious producer from
  // injecting data into a log buffer that belongs to a tracing session the
  // producer is not part of.
  // TODO this should be moved upstream into AsyncProducer, by communicating
  // upon M_Prd_SetupDataSource, which buffers it's allowed to write into.
  // if (!producer->is_allowed_target_buffer(buffer_id)) {
  //   PERFETTO_ELOG("Producer %" PRIu16
  //                 " tried to write into forbidden target buffer %" PRIu16,
  //                 producer_id_trusted, buffer_id);
  //   PERFETTO_DFATAL("Forbidden target buffer");
  //   chunks_discarded_++;
  //   return;
  // }

  // Same this below
  // If the writer was registered by the producer, it should only write into the
  // buffer it was registered with.
  // std::optional<BufferID> associated_buffer =
  //     producer->buffer_id_for_writer(writer_id);
  // if (associated_buffer && *associated_buffer != buffer_id) {
  //   PERFETTO_ELOG("Writer %" PRIu16 " of producer %" PRIu16
  //                 " was registered to write into target buffer %" PRIu16
  //                 ", but tried to write into buffer %" PRIu16,
  //                 writer_id, producer_id_trusted, *associated_buffer,
  //                 buffer_id);
  //   PERFETTO_DFATAL("Wrong target buffer");
  //   chunks_discarded_++;
  //   return;
  // }
}

void TracingServiceImplV2::UnregisterDataSource(
    base::AsyncHandle<AsyncProducer> producer,
    const std::string& ds_name) {
  for (TracingSessionAsyncState& ts : sessions_) {
    if (ts.producers.count(producer)) {
      // Tell the session to stop all the data source instances that match
      // the given name for the given producer.
      // TracingSession will handle the lifecycle of START/STOP-ing data source
      // instances for the producer.
      ts.session.Send(M_Session_UnregisterDataSource(producer, ds_name));
    }
  }

  for (auto it = data_sources_.begin(); it != data_sources_.end(); ++it) {
    if (it->second.producer == producer &&
        it->second.descriptor.name() == ds_name) {
      data_sources_.erase(it);
      return;
    }
  }
}

void TracingServiceImplV2::On(M_SvcCns_QueryServiceState msg) {
  const auto& args = msg.args;
  auto svc_state = std::make_shared<TracingServiceState>();

  svc_state->set_tracing_service_version(base::GetVersionString());

  for (const auto& kv : data_sources_) {
    if (args.sessions_only)
      break;
    const auto& registered_data_source = kv.second;
    auto* data_source = svc_state->add_data_sources();
    *data_source->mutable_ds_descriptor() = registered_data_source.descriptor;
    // TODO producer ID via readonly.
    // data_source->set_producer_id(static_cast<int>(registered_data_source.producer_id));
  }

  for (auto& p : producers_) {
    // base::ignore_result(p);
    PERFETTO_DLOG("Producer id: %d", p.first.attrs().id);
  }

  base::AsyncJoin<M_Session_QueryState::Task> joiner;
  for (auto& s : sessions_) {
    joiner.Add(s.session.SendWithReply(M_Session_QueryState(), task_runner_));
  }

  joiner.WaitAll(
      task_runner(),
      [svc_state,
       msg](std::list<base::OptionalMsg<M_Session_QueryState_Reply>> sessions) {
        int num_sessions = 0;
        int num_started = 0;
        for (auto& s : sessions) {
          if (!s.has_value())
            continue;
          if (!IsCloneAllowed(msg.req_uid, s->session_state.consumer_uid(),
                              s->session_state.bugreport_score())) {
            continue;
          }
          ++num_sessions;
          num_started += s->session_state.is_started() ? 1 : 0;
          *svc_state->add_tracing_sessions() = s->session_state;
        }
        svc_state->set_num_sessions(num_sessions);
        svc_state->set_num_sessions_started(num_started);
        svc_state->set_supports_tracing_sessions(true);
        msg.reply.Send(M_SvcCns_QueryServiceState_Reply(std::move(*svc_state)));
      });
}

// Boring stuff below
// -----------------------------------------------------------------------------

std::unique_ptr<TracingService::ConsumerEndpoint>
TracingServiceImplV2::ConnectConsumer(Consumer*, uid_t) {
  return nullptr;  // TODO
}

std::unique_ptr<TracingService::RelayEndpoint>
TracingServiceImplV2::ConnectRelayClient(RelayClientID) {
  return nullptr;  // TODO
}

void TracingServiceImplV2::On(M_SvcPrd_RegisterDataSource) {}
void TracingServiceImplV2::On(M_SvcPrd_UpdateDataSource) {}
void TracingServiceImplV2::On(M_SvcPrd_UnregisterDataSource) {}
void TracingServiceImplV2::On(M_SvcPrd_ActivateTriggers) {}
void TracingServiceImplV2::On(M_SvcPrd_NotifyDataSourceStarted) {}
void TracingServiceImplV2::On(M_SvcPrd_NotifyDataSourceStopped) {}
void TracingServiceImplV2::On(M_SvcPrd_NotifyFlushDoneForProducer) {}

namespace {

std::tuple<size_t /*shm_size*/, size_t /*page_size*/> EnsureValidShmSizes(
    size_t shm_size,
    size_t page_size) {
  // Theoretically the max page size supported by the ABI is 64KB.
  // However, the current implementation of TraceBuffer (the non-shared
  // userspace buffer where the service copies data) supports at most
  // 32K. Setting 64K "works" from the producer<>consumer viewpoint
  // but then causes the data to be discarded when copying it into
  // TraceBuffer.
  constexpr size_t kMaxPageSize = 32 * 1024;
  static_assert(kMaxPageSize <= SharedMemoryABI::kMaxPageSize, "");

  if (page_size == 0)
    page_size = TracingService::kDefaultShmPageSize;
  if (shm_size == 0)
    shm_size = TracingService::kDefaultShmSize;

  page_size = std::min<size_t>(page_size, kMaxPageSize);
  shm_size = std::min<size_t>(shm_size, TracingServiceImplV2::kMaxShmSize);

  // The tracing page size has to be multiple of 4K. On some systems (e.g. Mac
  // on Arm64) the system page size can be larger (e.g., 16K). That doesn't
  // matter here, because the tracing page size is just a logical partitioning
  // and does not have any dependencies on kernel mm syscalls (read: it's fine
  // to have trace page sizes of 4K on a system where the kernel page size is
  // 16K).
  bool page_size_is_valid = page_size >= SharedMemoryABI::kMinPageSize;
  page_size_is_valid &= page_size % SharedMemoryABI::kMinPageSize == 0;

  // Only allow power of two numbers of pages, i.e. 1, 2, 4, 8 pages.
  size_t num_pages = page_size / SharedMemoryABI::kMinPageSize;
  page_size_is_valid &= (num_pages & (num_pages - 1)) == 0;

  if (!page_size_is_valid || shm_size < page_size ||
      shm_size % page_size != 0) {
    return std::make_tuple(TracingService::kDefaultShmSize,
                           TracingService::kDefaultShmPageSize);
  }
  return std::make_tuple(shm_size, page_size);
}

bool IsCloneAllowed(uid_t cloner_uid, uid_t session_uid, int bugreport_score) {
  if (cloner_uid == 0)
    return true;  // Root is always allowed to clone everything.
  if (cloner_uid == session_uid)
    return true;  // Allow cloning if the uids match.
#if PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID)
  // On Android allow shell to clone sessions marked as exported for bugreport.
  // Dumpstate (invoked by adb bugreport) invokes commands as shell.
  if (clone_uid == AID_SHELL && bugreport_score > 0)
    return true;
#else
  base::ignore_result(bugreport_score);
#endif
  return false;
}

}  // namespace
}  // namespace perfetto
