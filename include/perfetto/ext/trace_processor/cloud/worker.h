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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_WORKER_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_WORKER_H_

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/trace_processor/cloud/session_shard.h"

#include <functional>
#include <memory>

namespace perfetto {
namespace trace_processor {
namespace cloud {

class Environment;

class Worker {
 public:
  static std::unique_ptr<Worker> CreateInstance(base::TaskRunner*,
                                                std::string worker_id,
                                                std::unique_ptr<Environment>);

  explicit Worker(std::string worker_id) : worker_id_(std::move(worker_id)) {}
  virtual ~Worker();

  virtual std::unique_ptr<SessionShard> NewSessionShard(
      SessionShard::Callback*) = 0;

  const std::string& worker_id() const { return worker_id_; }

 private:
  std::string worker_id_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_WORKER_H_
