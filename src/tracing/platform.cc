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

#include "perfetto/tracing/platform.h"
#include "perfetto/tracing/internal/tracing_tls.h"
#include "perfetto/tracing/trace_writer_base.h"

namespace perfetto {

PlatformThreadLocalObject::~PlatformThreadLocalObject() = default;
Platform::~Platform() = default;

// static
std::unique_ptr<PlatformThreadLocalObject>
PlatformThreadLocalObject::CreateInstance() {
  return std::unique_ptr<PlatformThreadLocalObject>(new internal::TracingTLS());
}

PlatformThreadLocalObject*
PlatformThreadLocalObject::GetFakeInstanceForTlsDtor() {
  // Returns a fake TLS state that is used to handle re-entrancy on TLS dtor.
  // This is the problem: when a thread exits, the at-thread-exit destroys the
  // TracingTLS. As part of that the various TraceWriter for the active data
  // sources are destroyd. A TraceWriter dtor will issue a PostTask on the IPC
  // thread to issue a final flush and unregister its ID with the service.
  // The PostTask, in chromium, might have a trace event that will try to
  // re-enter the tracing system. We cannot call GetOrCreateTLS at that point
  // because we are in the process of destroying the TLS instance. Instead we
  // return a fake instance. We carefully rely on the fact that all the tracing
  // path that will be invoked during thread exit will early out if
  // |is_in_trace_point| == true. In essence, when destroying the TLS object,
  // we replace it with a (global, shared across threads) object that pretends
  // to be always in the middle of a trace point.
  static internal::TracingTLS* init_once = [] {
    internal::TracingTLS* instance = new internal::TracingTLS();
    instance->is_in_trace_point = true;
    for (auto& ds : instance->data_sources_tls)
      ds.root_tls = instance;
    return instance;
  }();
  // If this check fails, something is not going as expected and some code is
  // clearing the |is_in_trace_point| re-entrancy protection flag. This will
  // likely cause other bugs further down the road, because the per-data-source
  // state is null-initialized in the fake instance we create here.
  PERFETTO_CHECK(init_once->is_in_trace_point);
  return init_once;
}

}  // namespace perfetto
