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

#ifndef SRC_TRACING_SERVICE_ASYNC_MESSAGES_H_
#define SRC_TRACING_SERVICE_ASYNC_MESSAGES_H_

#include <list>
#include <vector>

#include "perfetto/ext/base/async.h"
#include "perfetto/ext/tracing/core/basic_types.h"
#include "perfetto/ext/tracing/core/client_identity.h"
#include "perfetto/ext/tracing/core/commit_data_request.h"
#include "perfetto/ext/tracing/core/tracing_service.h"  // For QueryServiceStateArgs
#include "perfetto/tracing/core/data_source_config.h"
#include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/core/flush_flags.h"
#include "perfetto/tracing/core/forward_decls.h"
#include "perfetto/ext/base/scoped_file.h"

#include "protos/perfetto/common/tracing_service_state.gen.h"

// This file defines the Async messages exchanged between the various tasks
// that the service is made of (TracingServiceImpl, AsyncProducer,
// TracingSession, etc).
// This is to avoid cyclic header dependencies where A includes B and
// B includes A, just because A and B exchange messages with each other.

namespace perfetto {

class TracingServiceImplV2;
class AsyncProducer;
class AsyncConsumer;
class FlushTask;
class TracePacket;
class AsyncTraceFileWriter;

// Service > Producer

struct M_Producer_Initialize : public base::AsyncMessageBase {
  base::AsyncHandle<TracingServiceImplV2> tracing_svc;
  ClientIdentity client_identity;
};

// TracingSession > Producer

// Producer > Service

struct M_SvcPrd_RegisterDataSource : public base::AsyncMessageBase {
  explicit M_SvcPrd_RegisterDataSource(base::AsyncHandle<AsyncProducer> p,
                                       DataSourceDescriptor dsd)
      : producer(std::move(p)), ds_descriptor(std::move(dsd)) {}

  base::AsyncHandle<AsyncProducer> producer;
  DataSourceDescriptor ds_descriptor;
};

struct M_SvcPrd_UpdateDataSource : public base::AsyncMessageBase {
  explicit M_SvcPrd_UpdateDataSource(base::AsyncHandle<AsyncProducer> p,
                                     DataSourceDescriptor dsd)
      : producer(std::move(p)), ds_descriptor(std::move(dsd)) {}

  base::AsyncHandle<AsyncProducer> producer;
  DataSourceDescriptor ds_descriptor;
};

// This message is identical to M_Session_UnregisterDataSource, for the this
// reason: the same message propagates in two stages across 3 async tasks:
// 1. Initially when the AsyncProducer tells it's going away to the service.
// 2. As a reaction, the TracingService broadcasts the same message to each
//    AsyncTracingSession that involves the Producer.
// Technically they could be the same class. However we differentiate them just
// to to keep naming of consistent and to reduce codesearch ambiguity.
struct M_SvcPrd_UnregisterDataSource : public base::AsyncMessageBase {
  explicit M_SvcPrd_UnregisterDataSource(base::AsyncHandle<AsyncProducer> p,
                                         std::string n)
      : producer(p), ds_name(std::move(n)) {}

  base::AsyncHandle<AsyncProducer> producer;
  std::string ds_name;
};

struct M_SvcPrd_NotifyDataSourceStarted : public base::AsyncMessageBase {
  explicit M_SvcPrd_NotifyDataSourceStarted(base::AsyncHandle<AsyncProducer> p,
                                            DataSourceInstanceID id)
      : producer(std::move(p)), ds_id(id) {}

  base::AsyncHandle<AsyncProducer> producer;
  DataSourceInstanceID ds_id;
};

struct M_SvcPrd_NotifyDataSourceStopped : public base::AsyncMessageBase {
  explicit M_SvcPrd_NotifyDataSourceStopped(base::AsyncHandle<AsyncProducer> p,
                                            DataSourceInstanceID id)
      : producer(std::move(p)), ds_id(id) {}

  base::AsyncHandle<AsyncProducer> producer;
  DataSourceInstanceID ds_id;
};

struct CommitDataRequestBody {
  ProducerID producer_id;
  ClientIdentity client_identity;
  WriterID writer_id;
  ChunkID chunk_id;
  BufferID buffer_id;
  uint16_t num_fragments;
  uint8_t chunk_flags;
  bool chunk_complete;
  size_t data_size;

  // This is really SharedMemoryABI::kMaxPageSize. Just avoiding an #include. A
  // static_assert in async_producer.cc checks they are in sync.
  uint8_t data[64 * 1024];
};

// TODO: This should be called just M_SvcPrd_CommitData but i'm calling it this
// way so it's clear to diff old and new code and see where this comes from.
struct M_SvcPrd_CopyProducerPageIntoLogBuffer : public base::AsyncMessageBase {
  explicit M_SvcPrd_CopyProducerPageIntoLogBuffer(
      base::AsyncHandle<AsyncProducer> p)
      : producer(std::move(p)) {}

  base::AsyncHandle<AsyncProducer> producer;

  // This is a unique_ptr just to reduce the std::move cost when we forward the
  // message across AsyncProducer > TracingSvc > AsyncTracingSession
  // (we'd have to do an allocation for the payload anyways)
  std::vector<std::unique_ptr<CommitDataRequestBody>> commits;

  std::vector<CommitDataRequest::ChunkToPatch> chunks_to_patch;
};

struct M_SvcPrd_ActivateTriggers : public base::AsyncMessageBase {
  explicit M_SvcPrd_ActivateTriggers(base::AsyncHandle<AsyncProducer> p,
                                     std::vector<std::string> t)
      : producer(std::move(p)), triggers(std::move(t)) {}

  base::AsyncHandle<AsyncProducer> producer;
  std::vector<std::string> triggers;
};

struct M_SvcPrd_NotifyFlushDoneForProducer : public base::AsyncMessageBase {
  explicit M_SvcPrd_NotifyFlushDoneForProducer(
      base::AsyncHandle<AsyncProducer> p,
      FlushRequestID id)
      : producer(std::move(p)), flush_id(id) {}

  base::AsyncHandle<AsyncProducer> producer;
  FlushRequestID flush_id;
};

struct M_SvcPrd_Disconnected : public base::AsyncMessageBase {
  explicit M_SvcPrd_Disconnected(base::AsyncHandle<AsyncProducer> p)
      : producer(std::move(p)) {}
  base::AsyncHandle<AsyncProducer> producer;
};

// Service > Producer

struct M_Prd_OnConnect : public base::AsyncMessageBase {};

struct M_Prd_SetupDataSource : public base::AsyncMessageBase {
  M_Prd_SetupDataSource(DataSourceInstanceID id, DataSourceConfig cfg)
      : ds_id(id), ds_config(std::move(cfg)) {}

  DataSourceInstanceID ds_id;
  DataSourceConfig ds_config;
};

struct M_Prd_StartDataSource : public base::AsyncMessageBase {
  M_Prd_StartDataSource(DataSourceInstanceID id, DataSourceConfig cfg)
      : ds_id(id), ds_config(std::move(cfg)) {}

  DataSourceInstanceID ds_id;
  DataSourceConfig ds_config;
};

struct M_Prd_StopDataSource : public base::AsyncMessageBase {
  explicit M_Prd_StopDataSource(DataSourceInstanceID id) : ds_id(id) {}

  DataSourceInstanceID ds_id;
};

struct M_Prd_Flush : public base::AsyncMessageBase {
  explicit M_Prd_Flush(FlushRequestID fid,
                       std::vector<DataSourceInstanceID> ids,
                       FlushFlags f)
      : flush_id(fid), ds_ids(std::move(ids)), flags(f) {}

  FlushRequestID flush_id;
  std::vector<DataSourceInstanceID> ds_ids;
  FlushFlags flags;
};

struct M_Prd_ClearIncrementalState : public base::AsyncMessageBase {
  explicit M_Prd_ClearIncrementalState(std::vector<DataSourceInstanceID> ids)
      : ds_ids(std::move(ids)) {}

  std::vector<DataSourceInstanceID> ds_ids;
};

// Consumer > Service

struct M_SvcCns_Disconnected : public base::AsyncMessageBase {
  explicit M_SvcCns_Disconnected(base::AsyncHandle<AsyncConsumer> c)
      : consumer(std::move(c)) {}
  base::AsyncHandle<AsyncConsumer> consumer;
};

struct M_SvcCns_QueryServiceState_Reply : public base::AsyncMessageBase {
  explicit M_SvcCns_QueryServiceState_Reply(TracingServiceState ss)
      : service_state(std::move(ss)) {}
  TracingServiceState service_state;
};

struct M_SvcCns_QueryServiceState
    : public base::AsyncMessageWithReply<M_SvcCns_QueryServiceState_Reply> {
  explicit M_SvcCns_QueryServiceState(ConsumerEndpoint::QueryServiceStateArgs a,
                                      uid_t u)
      : args(std::move(a)), req_uid(u) {}

  ConsumerEndpoint::QueryServiceStateArgs args;
  uid_t req_uid;  // UID of the consumer who made the request.
};

// Consumer > TracingSession

struct M_Session_ReadIntoConsumer : public base::AsyncMessageBase {
  explicit M_Session_ReadIntoConsumer(base::AsyncHandle<AsyncConsumer> c)
      : consumer(std::move(c)) {}

  base::AsyncHandle<AsyncConsumer> consumer;
};

// TracingSession > AsyncTraceFileWriter
struct M_Session_ReadIntoFile : public base::AsyncMessageBase {
  // explicit M_Session_ReadIntoFile(base::AsyncHandle<AsyncTraceFileWriter> f)
  //     : file_writer(std::move(f)) {}

  // base::AsyncHandle<AsyncTraceFileWriter> file_writer;
};

// Service > TracingSession

struct M_Session_Initialize : public base::AsyncMessageBase {
  TracingSessionID tsid;
  base::AsyncHandle<AsyncConsumer> consumer;
};

struct M_Session_Enable : public base::AsyncMessageBase {
  std::shared_ptr<const TraceConfig> trace_config;

  // The FD coming from the IPC layer. Only used when setting
  // TraceConfig::write_into_file == true and the FD is passed by the consumer
  // (rather than using TraceConfig::output_path).
  base::ScopedFile trace_fd;
};

struct M_Session_Start : public base::AsyncMessageBase {
};

struct M_Session_Disable : public base::AsyncMessageBase {
  explicit M_Session_Disable(bool di) : disable_immediately(di) {}

  bool disable_immediately = false;
};

// This message is used in two places:
// 1. When the AsyncProducer tells that to the TracingService.
// 2. As a reaction, the TracingService broadcasts the same message to each
//    AsyncTracingSession that involves the Producer.
struct M_Session_UnregisterDataSource : public base::AsyncMessageBase {
  explicit M_Session_UnregisterDataSource(base::AsyncHandle<AsyncProducer> p,
                                          std::string n)
      : producer(p), ds_name(std::move(n)) {}

  base::AsyncHandle<AsyncProducer> producer;
  std::string ds_name;
};

struct M_Session_Flush : public base::AsyncMessageBase {
  base::AsyncHandle<FlushTask> flush_task;
};

struct M_Session_ScrapeBuffers : public base::AsyncMessageBase {
  explicit M_Session_ScrapeBuffers(base::AsyncHandle<AsyncProducer> p)
      : producer(p) {}
  base::AsyncHandle<AsyncProducer> producer;
};

using M_Session_CopyProducerPageIntoLogBuffer =
    M_SvcPrd_CopyProducerPageIntoLogBuffer;

struct M_Session_QueryState_Reply : public base::AsyncMessageBase {
  explicit M_Session_QueryState_Reply(TracingServiceState::TracingSession ss)
      : session_state(std::move(ss)) {}

  TracingServiceState::TracingSession session_state;
};

struct M_Session_QueryState
    : public base::AsyncMessageWithReply<M_Session_QueryState_Reply> {};

// Producer > TracingSession

struct M_Session_NotifyDataSourceStopped : public base::AsyncMessageBase {
  M_Session_NotifyDataSourceStopped(base::AsyncHandle<AsyncProducer> p,
                                    DataSourceInstanceID id)
      : producer(p), instance_id(id) {}
  base::AsyncHandle<AsyncProducer> producer;
  DataSourceInstanceID instance_id;
};

// TracingSession > Consumer

struct M_Consumer_ReadBuffersData : public base::AsyncMessageBase {
  std::vector<TracePacket> packets;
  bool has_more = false;
};

// TracingSession > AsyncTraceFileWriter
struct M_FileWriter_Initialize : public base::AsyncMessageBase {
  explicit M_FileWriter_Initialize(base::ScopedFile f, uint64_t mfs, uint32_t wp) : trace_file(std::move(f)), max_file_size_bytes(mfs), write_period_ms(wp) {}

  base::ScopedFile trace_file;
  uint64_t max_file_size_bytes = 0;
  uint32_t write_period_ms = 0;
};

struct M_FileWriter_ReadBuffersData : public base::AsyncMessageBase {
  std::vector<TracePacket> packets;
  bool has_more = false;
};

struct M_FileWriter_PeriodicTick : public base::AsyncMessageBase {};

struct M_FileWriter_Stop : public base::AsyncMessageBase {};

struct M_FileWriter_Teminated : public base::AsyncMessageBase {
  explicit M_FileWriter_Teminated(uint64_t bw) : bytes_written(bw) {}
  uint64_t bytes_written;
};

struct M_Consumer_DataSourceInstanceStateChange
    : public base::AsyncMessageBase {
  enum State { STARTED, STOPPED };
  std::string producer_name;
  std::string ds_name;
  State state;
};

struct M_Consumer_AllDataSourcesStarted : public base::AsyncMessageBase {};

}  // namespace perfetto

#endif  // SRC_TRACING_SERVICE_ASYNC_MESSAGES_H_
