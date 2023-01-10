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
#include <vector>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "perfetto/ext/trace_processor/cloud/worker_session.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class WorkerImpl : public Worker {
 public:
  WorkerImpl(std::string worker_id,
             std::vector<base::TaskRunner*> trace_processor_task_runners,
             std::unique_ptr<Environment>);

  base::Future<std::unique_ptr<WorkerSession>> NewSession(
      const std::string& session_id) override;

 private:
  std::vector<base::TaskRunner*> trace_processor_task_runners_;
  std::unique_ptr<Environment> env_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_WORKER_IMPL_H_
