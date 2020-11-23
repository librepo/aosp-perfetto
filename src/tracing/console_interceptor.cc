/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "perfetto/tracing/console_interceptor.h"

#include "perfetto/base/proc_utils.h"
#include "perfetto/base/thread_utils.h"

#include "protos/perfetto/common/interceptor_descriptor.gen.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "protos/perfetto/trace/track_event/track_event.pbzero.h"

namespace perfetto {

ConsoleInterceptor::~ConsoleInterceptor() = default;

ConsoleInterceptor::ThreadLocalState::ThreadLocalState() {
  int64_t pid = static_cast<int64_t>(base::GetProcessId());
  int64_t tid = static_cast<int64_t>(base::GetThreadId());
  snprintf(message_prefix_, sizeof(message_prefix_), "%" PRId64 ":%" PRId64,
           pid, tid);
}

ConsoleInterceptor::ThreadLocalState::~ThreadLocalState() = default;

// static
void ConsoleInterceptor::Register() {
  perfetto::protos::gen::InterceptorDescriptor desc;
  desc.set_name("console");
  Interceptor<ConsoleInterceptor>::Register(desc);
}

// static
void ConsoleInterceptor::OnTracePacket(InterceptorContext context) {
  auto contiguous_data = context.GetContiguousData();
  perfetto::protos::pbzero::TracePacket::Decoder packet(contiguous_data.data,
                                                        contiguous_data.size);

  auto& tls = context.GetThreadLocalState();
  if (packet.sequence_flags() &
      perfetto::protos::pbzero::TracePacket::SEQ_INCREMENTAL_STATE_CLEARED) {
    tls.event_names.clear();
  }
  if (packet.has_interned_data()) {
    perfetto::protos::pbzero::InternedData::Decoder interned_data(
        packet.interned_data());
    for (auto it = interned_data.event_names(); it; it++) {
      perfetto::protos::pbzero::EventName::Decoder entry(*it);
      tls.event_names[entry.iid()] = entry.name().ToStdString();
    }
  }
  if (!packet.has_track_event())
    return;
  perfetto::protos::pbzero::TrackEvent::Decoder track_event(
      packet.track_event());

  uint64_t name_iid = 0;
  size_t depth = tls.event_name_stack.size();
  switch (track_event.type()) {
    case protos::pbzero::TrackEvent::TYPE_SLICE_BEGIN:
      name_iid = track_event.name_iid();
      tls.event_name_stack.push_back(name_iid);
      break;
    case protos::pbzero::TrackEvent::TYPE_INSTANT:
      name_iid = track_event.name_iid();
      break;
    case protos::pbzero::TrackEvent::TYPE_SLICE_END:
      if (!tls.event_name_stack.empty()) {
        name_iid = tls.event_name_stack.back();
        tls.event_name_stack.pop_back();
        depth--;
      }
      break;
    case protos::pbzero::TrackEvent::TYPE_COUNTER:
    case protos::pbzero::TrackEvent::TYPE_UNSPECIFIED:
      break;
  }
  if (!name_iid)
    return;
  printf("%08ld %s ", packet.timestamp(), tls.message_prefix_);
  for (size_t i = 0; i < depth; i++) {
    printf("-  ");
  }
  printf("%s\n", tls.event_names[name_iid].c_str());
}

}  // namespace perfetto
