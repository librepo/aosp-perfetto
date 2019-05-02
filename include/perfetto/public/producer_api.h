/*
 * Copyright (C) 2018 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_PUBLIC_PRODUCER_API_H_
#define INCLUDE_PERFETTO_PUBLIC_PRODUCER_API_H_

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

// No perfetto headers should be leaked here.
// Only protozero is allowed.

#include "perfetto/protozero/message.h"
#include "perfetto/protozero/message_handle.h"
#include "perfetto/public/context.h"
#include "perfetto/public/internal.h"
#include "perfetto/public/trace_writer_base.h"
#include "perfetto/trace/trace_packet.pbzero.h"

#define PERFETTO_API_UNLIKELY(_x) __builtin_expect(!!(_x), 0)

// TLS structure:
// 1 thread -> 1 TLS -> array[data sources] -> array[trace writers]

namespace perfetto {

// TODO unnest the class from TracingService so it can be forward declared.
class ProducerEndpoint;
class Producer;
class DataSourceDescriptor;
class DataSourceConfig;
class DataSourceBase;

class DataSourceBase {
 public:
  virtual ~DataSourceBase();

  // TODO: introduce SetupArgs, StartArgs, StopArgs. It's better for API compat.
  virtual void OnSetup(const DataSourceConfig&) = 0;
  virtual void OnStart() = 0;
  virtual void OnStop() = 0;

  protozero::Message* NewTracePacket();
};

// TODO can we avoid exposing the DSD argument? Can this be bytes?
// Think on how this can possibly be extended.
// virtual void GetDescriptor(DataSourceDescriptor*);

template <typename T>
class DataSource : public DataSourceBase {
 public:
  struct RegisterArgs {
    const char* name;
    const DataSourceDescriptor* descriptor;
  };

  // TODO pass arg here.
  template <typename PacketType, typename LambdaType>
  static void Trace(LambdaType tracing_fn) {
    constexpr auto kMaxSessions = internal::kMaxSessions;
    auto sessions =
        static_state_.enabled_sessions.load(std::memory_order_relaxed);
    if (!PERFETTO_API_UNLIKELY(sessions))
      return;
    for (uint32_t i = 0; i < kMaxSessions; i++) {
      if (!(sessions & (1 << i)))
        continue;
      perfetto::internal::Session& session = *static_state_.session(i);

      if (PERFETTO_API_UNLIKELY(!tls_state_)) {
        tls_state_ = Context::Get()->GetDataSourceTLS(static_state_.id);
        if (!tls_state_) {
          assert(false);
          return;  // TODO: fail with out-of-slots error here?
        }
        // TODO initialize
      }

      auto& trace_writers = tls_state_->trace_writers;
      TraceWriterBase* trace_writer = trace_writers[i].get();
      if (PERFETTO_API_UNLIKELY(!trace_writer)) {
        trace_writers[i] =
            Context::Get()->CreateThreadLocalTraceWriter(session.buffer_id);
        trace_writer = trace_writers[i].get();
        if (!trace_writer) {
          assert(false);
          return;  // TODO: fail with out-of-slots error here?
        }
      }

      // TODO maybe here we need a tls_state_.valid bool to prevent thread
      // exit fiascos.

      auto packet = trace_writer->NewTracePacket();
      tracing_fn(&*packet);

      // std::lock_guard<std::mutex> guard(session.lock);
    }
  }

  // Static state. Accessed by the static Trace() method.
  static internal::DataSourceStaticState static_state_;
  static thread_local internal::DataSourceThreadLocalState* tls_state_;
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_PRODUCER_API_H_
