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

#include "perfetto/ext/trace_processor/cloud/assigner.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/ext/trace_processor/cloud/manager_session.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "perfetto/ext/trace_processor/cloud/worker_session.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

Manager::~Manager() = default;
ManagerSession::~ManagerSession() = default;

Worker::~Worker() = default;
WorkerSession::~WorkerSession() = default;

Environment::~Environment() = default;

TraceAssigner::~TraceAssigner() = default;

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
