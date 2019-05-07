/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "perfetto/public/internal/tracing_impl.h"

#include "perfetto/public/tracing.h"
#include "perfetto/public/trace_writer_base.h"
#include "perfetto/base/logging.h"

namespace perfetto {
namespace internal {

// static
TracingImpl* TracingImpl::instance_ = nullptr;

TracingTLS::~TracingTLS() = default;

TracingImpl::TracingImpl(const TracingInitArgs& args)
    : platform_(args.platform) {
  PERFETTO_CHECK(args.platform);

  if (args.backends & TracingInitArgs::Backends::kInProcess) {
  }
}

std::unique_ptr<TraceWriterBase> TracingImpl::CreateTraceWriter(
    uint32_t session_id,
    uint32_t buffer_id) {
  (void)session_id;
  (void)buffer_id;
  PERFETTO_CHECK(false);
}

}  // namespace internal
}  // namespace perfetto
