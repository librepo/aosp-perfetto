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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_WORKER_IMPL_H_
#define SRC_TRACE_PROCESSOR_CLOUD_WORKER_IMPL_H_

#include <memory>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/session_shard.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "src/trace_processor/cloud/session_shard_impl.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class WorkerImpl : public Worker {
 public:
  WorkerImpl(base::TaskRunner*,
             std::string worker_id,
             std::unique_ptr<Environment>);

  std::unique_ptr<SessionShard> NewSessionShard(
      SessionShard::Callback*) override;

 private:
  base::TaskRunner* task_runner_ = nullptr;
  std::unique_ptr<Environment> env_;

  base::FlatHashMap<SessionShard*, std::unique_ptr<SessionShardImpl>> shards_;

  PERFETTO_THREAD_CHECKER(thread_checker_)
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_WORKER_IMPL_H_
