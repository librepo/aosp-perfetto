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

#ifndef INCLUDE_PERFETTO_PUBLIC_INTERNAL_TRACING_IMPL_H_
#define INCLUDE_PERFETTO_PUBLIC_INTERNAL_TRACING_IMPL_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <memory>

#include "perfetto/public/internal/basic_types.h"
#include "perfetto/public/internal/tracing_tls.h"
#include "perfetto/public/platform.h"

namespace perfetto {

class TraceWriterBase;
struct TracingInitArgs;

namespace internal {

// This class acts as a bridge between the public API and the TracingBackend(s).
// It exposes a simplified view of the world to the API methods handling all the
// bookkeeping to map data source instances and trace writers to the various
// backends.
class TracingImpl {
 public:
  inline static TracingImpl* Get() { return instance_; }

  explicit TracingImpl(const TracingInitArgs&);

  inline TracingTLS* tls() {
    return static_cast<TracingTLS*>(platform_->GetOrCreateTheadLocalObject());
  }

  // Creates a new trace writer for the given session and target buffer.
  // It identifies the right backend for the session and forwards the call to
  // the TracingBackend.
  std::unique_ptr<TraceWriterBase> CreateTraceWriter(uint32_t session_id,
                                                     uint32_t buffer_id);

 private:
  static TracingImpl* instance_;

  Platform* platform_ = nullptr;
};

}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_INTERNAL_TRACING_IMPL_H_
