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

#ifndef SRC_TRACING_SERVICE_ASYNC_TRACING_SESSION_H_
#define SRC_TRACING_SERVICE_ASYNC_TRACING_SESSION_H_

#include <algorithm>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "perfetto/ext/base/async.h"

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/circular_queue.h"
#include "perfetto/ext/base/periodic_task.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/base/uuid.h"
#include "perfetto/ext/tracing/core/basic_types.h"
#include "perfetto/tracing/core/data_source_config.h"
#include "perfetto/tracing/core/forward_decls.h"
#include "perfetto/tracing/core/trace_config.h"
#include "src/tracing/service/async_messages.h"

namespace protozero {
class MessageFilter;
}

namespace perfetto {

class AsyncConsumer;
class DataSourceInstance;
class Producer;
class SharedMemory;
class SharedMemoryArbiterImpl;
class TraceBuffer;
class TracePacket;

struct AsyncTracingSessionAttrs : public base::AsyncTaskReadonlyAttrs {
  AsyncTracingSessionAttrs(TracingSessionID _id,
                           base::Uuid _uuid,
                           TraceConfig c)
      : id(_id), uuid(std::move(_uuid)), config(std::move(c)) {}
  TracingSessionID id;
  base::Uuid uuid;
  TraceConfig config;  // TODO not sure if we need this after all
};

// Holds the state of a tracing session. A tracing session is uniquely bound
// a specific Consumer. Each Consumer can own one or more sessions.
// AsyncTracingSession's lifetime is directly managed by TracingServiceImplV2
// which fully owns the instances via the std::list<AsyncTracingSession>. This
// implies that TracingServiceV2 and AsyncTracingSession live on the same
// TaskRunner.
class AsyncTracingSession : public base::AsyncTask<AsyncTracingSession,
                                                   base::AsyncMessageBase,
                                                   AsyncTracingSessionAttrs> {
 public:
  enum class State {
    DISABLED = 0,
    CONFIGURED,
    STARTED,
    DISABLING_WAITING_STOP_ACKS,
    CLONED_READ_ONLY,
  };

  AsyncTracingSession(std::shared_ptr<DataSourceInstanceID>,
                      std::optional<WriteIntoFileParams>,
                      std::unique_ptr<protozero::MessageFilter>,
                      bool compress_deflate,
    std::vector<BufferID> buffers_index,
    std::map<BufferID, std::unique_ptr<TraceBuffer>> buffers);
  AsyncTracingSession(const AsyncTracingSession&) = delete;
  AsyncTracingSession& operator=(const AsyncTracingSession&) = delete;
  AsyncTracingSession(AsyncTracingSession&&) = delete;
  AsyncTracingSession& operator=(AsyncTracingSession&&) = delete;

  // Called immediately after a new data source is registered, to check if it
  // should join the existing session.
  void MaybeAddNewDataSourceToSession(const DataSourceDescriptor&,
                                      base::AsyncHandle<AsyncProducer>);

  // Called when the producer is going away.
  void RemoveProducer(base::AsyncHandle<AsyncProducer>);

  void RemoveAllDataSourceInstancesFor(const base::AsyncHandle<AsyncProducer>&,
                                       const std::string& ds_name);

  // Async message handlers.
  void On(M_Session_Initialize);
  void On(M_Session_Enable);
  void On(M_Session_Start);
  void On(M_Session_Disable);
  void On(M_Session_Flush);
  void On(M_Session_ScrapeBuffers);
  void On(M_Session_CopyProducerPageIntoLogBuffer);
  void On(M_Session_QueryState);
  void On(M_Session_ReadIntoConsumer);
  void On(M_Session_ReadIntoFile);
  void On(M_FileWriter_Teminated);

  State state() const { return state_; }
  const TraceConfig& config() const { return config_; }
  uid_t consumer_uid() const { return consumer_uid_; }

 private:
  std::vector<TracePacket> ReadBuffers(size_t threshold, bool* has_more);

  DataSourceInstance* SetupDataSource(const TraceConfig::DataSource&,
                                      const TraceConfig::ProducerConfig&,
                                      const DataSourceDescriptor&,
                                      base::AsyncHandle<AsyncProducer>);
  void MaybeNotifyAllDataSourcesStarted();
  void NotifyDataSourceStopped(DataSourceInstance*);
  bool AllDataSourceInstancesStopped();

  // Checks whether |clone_uid| is allowed to clone the current tracing
  // session.
  bool IsCloneAllowed(uid_t clone_uid) const;

  const TracingSessionID id_;

  std::shared_ptr<DataSourceInstanceID> last_data_source_instance_id_;

  std::optional<WriteIntoFileParams> write_into_file_params_;

  // The consumer that started the session.
  // Can be nullptr if the consumer detached from the session.
  base::AsyncHandle<AsyncConsumer> consumer_;

  // Used when write_into_file = true. This offloads the I/O to the
  // AsyncTraceFileWriter async task, which can live on a different thread.
  base::AsyncHandle<AsyncTraceFileWriter> file_writer_;

  // Unix uid of the consumer. This is valid even after the consumer detaches
  // and does not change for the entire duration of the session. It is used to
  // prevent that a consumer re-attaches to a session from a different uid.
  uid_t consumer_uid_;

  std::list<DataSourceInstance> ds_instances_;

  std::map<BufferID, std::unique_ptr<TraceBuffer>> buffers_;

  // The list of triggers this session received while alive and the time they
  // were received at. This is used to insert 'fake' packets back to the
  // consumer so they can tell when some event happened. The order matches the
  // order they were received.
  struct TriggerInfo {
    uint64_t boot_time_ns;
    std::string trigger_name;
    std::string producer_name;
    uid_t producer_uid;
  };
  std::vector<TriggerInfo> received_triggers_;

  State state_ = State::DISABLED;

  // The trace config provided by the Consumer when calling
  // EnableTracing(), plus any updates performed by ChangeTraceConfig.
  TraceConfig config_;

  // List of data source instances that have been enabled on the various
  // producers for this tracing session.
  std::list<DataSourceInstance> data_source_instances_;

  // For each Flush(N) request, keeps track of the set of producers for which
  // we are still awaiting a NotifyFlushComplete(N) ack.
  // std::map<FlushRequestID, PendingFlush> pending_flushes;

  // For each Clone request, keeps track of the flushes acknowledgement that
  // we are still waiting for.
  // std::map<PendingCloneID, PendingClone> pending_clones;

  // PendingCloneID last_pending_clone_id_ = 0;

  // Maps a per-trace-session buffer index into the corresponding global
  // BufferID (shared namespace amongst all consumers). This vector has as
  // many entries as |config.buffers_size()|.
  std::vector<BufferID> buffers_index_;

  std::map<std::tuple<MachineID, ProducerID, WriterID>, PacketSequenceID>
      packet_sequence_ids_;
  PacketSequenceID last_packet_sequence_id_ = kServicePacketSequenceID;

  // Whether we should emit the trace stats next time we reach EOF while
  // performing ReadBuffers.
  bool should_emit_stats_ = false;

  // Whether we should emit the sync marker the next time ReadBuffers() is
  // called.
  bool should_emit_sync_marker_ = false;

  // Whether we put the initial packets (trace config, system info,
  // etc.) into the trace output yet.
  bool did_emit_initial_packets_ = false;

  // Whether we emitted clock offsets for relay clients yet.
  bool did_emit_remote_clock_sync_ = false;

  // Whether we should compress TracePackets after reading them.
  bool compress_deflate_ = false;

  bool write_into_file_ = false;

  // The number of received triggers we've emitted into the trace output.
  size_t num_triggers_emitted_into_trace_ = 0;

  // Packets that failed validation of the TrustedPacket.
  uint64_t invalid_packets_ = 0;

  // Flush() stats. See comments in trace_stats.proto for more.
  uint64_t flushes_requested_ = 0;
  uint64_t flushes_succeeded_ = 0;
  uint64_t flushes_failed_ = 0;

  // Outcome of the final Flush() done by FlushAndDisableTracing().
  // protos::gen::TraceStats_FinalFlushOutcome final_flush_outcome{};

  // Set to true on the first call to MaybeNotifyAllDataSourcesStarted().
  bool did_notify_all_data_source_started_ = false;

  // Stores all lifecycle events of a particular type (i.e. associated with a
  // single field id in the TracingServiceEvent proto).
  struct LifecycleEvent {
    explicit LifecycleEvent(uint32_t f_id, uint32_t m_size = 1)
        : field_id(f_id), max_size(m_size), timestamps(m_size) {}

    // The field id of the event in the TracingServiceEvent proto.
    uint32_t field_id;

    // Stores the max size of |timestamps|. Set to 1 by default (in
    // the constructor) but can be overriden in TraceSession constructor
    // if a larger size is required.
    uint32_t max_size;

    // Stores the timestamps emitted for each event type (in nanoseconds).
    // Emitted into the trace and cleared when the consumer next calls
    // ReadBuffers.
    base::CircularQueue<int64_t> timestamps;
  };
  std::vector<LifecycleEvent> lifecycle_events_;

  using ClockSnapshotData = ClockSnapshotVector;

  // Initial clock snapshot, captured at trace start time (when state goes to
  // TracingSession::STARTED). Emitted into the trace when the consumer first
  // calls ReadBuffers().
  ClockSnapshotData initial_clock_snapshot_;

  // Stores clock snapshots to emit into the trace as a ring buffer. This
  // buffer is populated both periodically and when lifecycle events happen
  // but only when significant clock drift is detected. Emitted into the trace
  // and cleared when the consumer next calls ReadBuffers().
  base::CircularQueue<ClockSnapshotData> clock_snapshot_ring_buffer_;

  // If the consumer detached the session, this variable defines the key used
  // for identifying the session later when reattaching.
  std::string detach_key_;

  // This is set when the Consumer calls sets |write_into_file| == true in the
  // TraceConfig. In this case this represents the file we should stream the
  // trace packets into, rather than returning it to the consumer via
  // OnTraceData().
  uint32_t write_period_ms_ = 0;
  uint64_t max_file_size_bytes_ = 0;
  uint64_t bytes_written_into_file_ = 0;

  // Periodic task for snapshotting service events (e.g. clocks, sync markers
  // etc)
  base::PeriodicTask snapshot_periodic_task_;

  // Deferred task that stops the trace when |duration_ms| expires. This is
  // to handle the case of |prefer_suspend_clock_for_duration| which cannot
  // use PostDelayedTask.
  base::PeriodicTask timed_stop_task_;

  // When non-NULL the packets should be post-processed using the filter.
  std::unique_ptr<protozero::MessageFilter> trace_filter_;
  uint64_t filter_input_packets_ = 0;
  uint64_t filter_input_bytes_ = 0;
  uint64_t filter_output_bytes_ = 0;
  uint64_t filter_errors_ = 0;
  uint64_t filter_time_taken_ns_ = 0;
  std::vector<uint64_t> filter_bytes_discarded_per_buffer_;

  // A randomly generated trace identifier. Note that this does NOT always
  // match the requested TraceConfig.trace_uuid_msb/lsb. Spcifically, it does
  // until a gap-less snapshot is requested. Each snapshot re-generates the
  // uuid to avoid emitting two different traces with the same uuid.
  base::Uuid trace_uuid_;

  // NOTE: when adding new fields here consider whether that state should be
  // copied over in DoCloneSession() or not. Ask yourself: is this a
  // "runtime state" (e.g. active data sources) or a "trace (meta)data state"?
  // If the latter, it should be handled by DoCloneSession()).

  PERFETTO_THREAD_CHECKER(thread_checker_)
};

}  // namespace perfetto

#endif  // SRC_TRACING_SERVICE_ASYNC_TRACING_SESSION_H_
