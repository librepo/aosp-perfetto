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

#include "src/tracing/service/tracing_service_impl.h"

#include <limits.h>
#include <string.h>

#include <algorithm>
#include <cinttypes>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <variant>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/ext/tracing/core/basic_types.h"
#include "perfetto/ext/tracing/core/consumer.h"
#include "perfetto/ext/tracing/core/observable_events.h"
#include "perfetto/ext/tracing/core/producer.h"
#include "perfetto/ext/tracing/core/shared_memory.h"
#include "perfetto/ext/tracing/core/trace_packet.h"
#include "perfetto/ext/tracing/core/trace_writer.h"
#include "perfetto/tracing/core/tracing_service_state.h"
#include "src/tracing/service/trace_buffer.h"

namespace perfetto {


// TODO imho composability is the biggest thing to be figured out
// e.g. if I have a Handle<TracingSession>
// - I cannot directly touch its state (Good)
// - I can send messages to it (Good) but only if the return is void
// - What if I want to send a message and get a result?
// - In my mind those shoudl be modelled as messages that Kick off a nested
//   AsyncTask.
// - Essentially I think what I'm saying is that each AsyncMessage that one can
//   send to an AsyncTask is either void or returns an AsyncTask.

// -----------------------------------------------------------------------------
// tracing_service/async.h
// -----------------------------------------------------------------------------


class AsyncMessage {};
class AsyncResult {};

class AsyncTaskBase {
  virtual void On(AsyncMessage) = 0;

 protected:
  void ExitBase(AsyncResult);
};

template <typename Messages, typename Result>
class AsyncTask : public AsyncTaskBase {
 protected:
  void Exit(Result r) { ExitBase(static_cast<AsyncResult>(r)); }
};

// AsyncHandle decouples lifetime of clients vs the actual thing.
// - The actual thing can live on a thread != the client.
// - If the actual thing dies, the handles are still valid but Send() is a noop.
// - When the actual thing dies, Join returns the AsyncResult.
// - AsyncHandle It should be chaply copiable and passable across threads.
// - The client is not supposed to know on which thread the actual thing lives.
//   Could be the same, could be another one.
// - TODO: unclear if timeouts should be a core primitive of AsyncTask (rather
//   than each taks implementing its own timeout logic), so the client can just
//   do Join(result, timeout).
template <typename Task>
class AsyncHandle {
 public:
  void Send(typename Task::AsyncMessages);

  // When the AsyncTask terminates, calls the passed callback with the result,
  // on handle_task_runner_.
  // TODO whether can be called only once or more.
  // TODO whether this should have a timeout argument.
  void Join(std::function<void(AsyncResult)>);

 private:
  // TODO we'll need some sort of TaskRunnerProxy if we want to support non-long
  // lived threads, where the thread itself might disappear.

  // The task runner where this handle lives.
  base::TaskRunner* handle_task_runner_;

  // The rask runner where the task_ lives.
  base::TaskRunner* dst_task_runner_;
  base::WeakPtr<Task> task_;
};


// -----------------------------------------------------------------------------
// tracing_service/tracing_session.h
// -----------------------------------------------------------------------------

class TracingSession : AsyncTaskBase {
 public:
  struct ScrapeSharemdMemoryBuffers {};
  using AsyncMessages = std::variant<ScrapeSharemdMemoryBuffers>;

  // Pretty much all TODO here.
 private:
};

// -----------------------------------------------------------------------------
// tracing_service/flush.h
// -----------------------------------------------------------------------------
struct Flush_Start : public AsyncMessage {
  std::map<AsyncHandle<Producer>, std::vector<DataSourceInstanceID>>
      data_source_instances;
  uint32_t timeout_ms;
};

struct Flush_NotifyDoneForProducer : public AsyncMessage {
  AsyncHandle<Producer> producer;
  FlushRequestID flush_request_id;
};

struct Flush_Timeout : public AsyncMessage {};

struct Flush_Result : public AsyncResult {
  explicit Flush_Result(bool s) : success(s) {}
  bool success;
};

using Flush_Messages = std::variant<  //
    Flush_Start,                      //
    Flush_NotifyDoneForProducer,      //
    Flush_Timeout                     //
    >;

class Flush : AsyncTask</*in*/Flush_Messages, /*out*/Flush_Result> {
 public:
 private:
  void On(Flush_Start) {}

  void On(Flush_NotifyDoneForProducer) {}

  void On(Flush_Timeout) {}

  void CompleteFlush() {
    std::vector<AsyncHandle<Producer>> producers;
    // TODO populate producers from the map below
    tracing_session_.Send(
        TracingSession::ScrapeSharemdMemoryBuffers{producers});
    AsyncTask::Exit(Flush_Result(/*success=*/true));
  }

 private:
  AsyncHandle<TracingSession> tracing_session_;
  std::map<AsyncHandle<Producer>, bool /*acked*/> producers_;
};

}  // namespace perfetto

int main() {
  return 0;
}