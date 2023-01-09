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
#include "perfetto/ext/trace_processor/cloud/session_shard.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "src/trace_processor/cloud/trace_processor_handle.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

Manager::~Manager() = default;

Session::~Session() = default;
Session::Callback::~Callback() = default;

Worker::~Worker() = default;

SessionShard::~SessionShard() = default;
SessionShard::Callback::~Callback() = default;

Environment::~Environment() = default;
Environment::FileReader::~FileReader() = default;
Environment::FileReader::Callback::~Callback() = default;

TraceAssigner::~TraceAssigner() = default;

TraceProcessorHandle::~TraceProcessorHandle() = default;
TraceProcessorHandle::Callback::~Callback() = default;

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
