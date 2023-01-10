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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_MANAGER_IMPL_H_
#define SRC_TRACE_PROCESSOR_CLOUD_MANAGER_IMPL_H_

#include <memory>
#include <string>
#include <vector>

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/ext/trace_processor/cloud/manager_session.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class WorkerSession;

class ManagerImpl : public Manager {
 public:
  ManagerImpl(std::vector<std::unique_ptr<Worker>>,
              std::unique_ptr<TraceAssigner>);

  base::Future<std::unique_ptr<ManagerSession>> NewSession() override;

 private:
  base::FlatHashMap<std::string, std::unique_ptr<Worker>> workers_;
  std::unique_ptr<TraceAssigner> assigner_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_MANAGER_IMPL_H_
