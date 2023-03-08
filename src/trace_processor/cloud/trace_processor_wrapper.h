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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_TRACE_PROCESSOR_WRAPPER_H_
#define SRC_TRACE_PROCESSOR_CLOUD_TRACE_PROCESSOR_WRAPPER_H_

#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/event_fd.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/threading/channel.h"
#include "perfetto/ext/base/threading/future.h"
#include "perfetto/ext/base/threading/poll.h"
#include "perfetto/ext/base/threading/stream.h"
#include "perfetto/ext/base/threading/thread_pool.h"
#include "perfetto/ext/base/waitable_event.h"
#include "perfetto/trace_processor/trace_processor.h"
#include "src/protozero/proto_ring_buffer.h"
#include "src/trace_processor/rpc/query_result_serializer.h"
#include "src/trace_processor/rpc/rpc.h"

namespace perfetto {
namespace protos {

class GroupQueryResponse;

}  // namespace protos
}  // namespace perfetto

namespace perfetto {
namespace trace_processor {
namespace cloud {

class TraceProcessorWrapper {
 public:
  enum Statefulness {
    kStateless,
  };

  TraceProcessorWrapper(std::string trace_path,
                        base::ThreadPool*,
                        Statefulness);
  ~TraceProcessorWrapper();

  base::Future<base::Status> LoadTrace(
      base::Stream<base::StatusOr<std::string>> file_stream);

  base::Stream<base::StatusOr<protos::GroupQueryResponse>> Query(
      const std::string& sql);

 private:
  struct SharedState {
    std::string trace_path;
    base::ThreadPool* thread_pool = nullptr;
    Statefulness statefulness = Statefulness::kStateless;
    std::unique_ptr<TraceProcessor> trace_processor;
    std::atomic<bool> trace_processor_busy = false;
  };
  struct QueryState {
    std::shared_ptr<SharedState> shared_state;
    std::unique_ptr<QueryResultSerializer> serializer;
    std::vector<uint8_t> result;
    bool has_more;
  };

  TraceProcessorWrapper(const TraceProcessorWrapper&) = delete;
  TraceProcessorWrapper& operator=(const TraceProcessorWrapper&) = delete;

  TraceProcessorWrapper(TraceProcessorWrapper&&) = delete;
  TraceProcessorWrapper& operator=(TraceProcessorWrapper&&) = delete;

  std::shared_ptr<SharedState> shared_state_;
  bool is_request_active_ = false;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_TRACE_PROCESSOR_WRAPPER_H_
