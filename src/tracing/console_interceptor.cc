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
#include "perfetto/ext/base/hash.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/tracing/internal/track_event_internal.h"

#include "protos/perfetto/common/interceptor_descriptor.gen.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "protos/perfetto/trace/track_event/track_event.pbzero.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace perfetto {
namespace {

constexpr int kMaxHue = 3 * 0xff;
constexpr uint8_t kBaseLightness = 64;
constexpr uint8_t kBgDarkness = 64;
constexpr ConsoleColor kAmbientColor{0x60, 0x60, 0x60};
constexpr ConsoleColor kBlackColor{0, 0, 0};
constexpr ConsoleColor kWhiteColor{0xff, 0xff, 0xff};

#define RGB_SET "\x1b[38;2;%d;%d;%dm"
#define RGB_SET_BG "\x1b[48;2;%d;%d;%dm"
#define RGB_RESET "\x1b[0m"

ConsoleColor HueToRGB(uint32_t hue) {
  PERFETTO_DCHECK(hue < kMaxHue);
  auto curve = [](uint32_t x) {
    int32_t dist = std::abs(static_cast<int32_t>(x) - 0xff);
    return static_cast<uint8_t>(0xff - std::min(dist, 0xff));
  };
  uint8_t r = curve((hue) % kMaxHue);
  uint8_t g = curve((hue + 0x100) % kMaxHue);
  uint8_t b = curve((hue + 0x200) % kMaxHue);
  return {r, g, b};
}

ConsoleColor Mix(ConsoleColor a, ConsoleColor b, uint8_t ratio) {
  return {
      static_cast<uint8_t>(a.r + (((b.r - a.r) * ratio) >> 8)),
      static_cast<uint8_t>(a.g + (((b.g - a.g) * ratio) >> 8)),
      static_cast<uint8_t>(a.b + (((b.b - a.b) * ratio) >> 8)),
  };
}

uint32_t CounterToHue(uint32_t counter) {
  uint32_t reversed =
      ((counter & 0x7) >> 2) | ((counter & 0x3)) | ((counter & 0x1) << 2);
  return reversed * kMaxHue / 8;
}

}  // namespace

ConsoleInterceptor::~ConsoleInterceptor() = default;

ConsoleInterceptor::ThreadLocalState::ThreadLocalState() {
  int64_t pid = static_cast<int64_t>(base::GetProcessId());
  int64_t tid = static_cast<int64_t>(base::GetThreadId());
  static std::atomic<uint32_t> thread_counter{};
  uint32_t thread_id = thread_counter.fetch_add(1u);
  auto thread_color = HueToRGB(CounterToHue(thread_id));
  thread_color = Mix(thread_color, kBlackColor, kBgDarkness);

  snprintf(message_prefix_.data(), message_prefix_.size(),
           RGB_SET_BG " " RGB_RESET RGB_SET " %" PRId64 ":%" PRId64,
           thread_color.r, thread_color.g, thread_color.b, kAmbientColor.r,
           kAmbientColor.g, kAmbientColor.b, pid, tid);

  for (uint32_t counter = 0; counter < 8; counter++) {
    uint32_t c =
        ((counter & 0x7) >> 2) | ((counter & 0x3)) | ((counter & 0x1) << 2);
    auto base_color = HueToRGB((c * kMaxHue / 8) % kMaxHue);
    for (size_t i = 0; i < stack_colors.size(); i++) {
      uint8_t lightness = static_cast<uint8_t>(
          kBaseLightness +
          (((i << 8) / stack_colors.size()) * (0xff - kBaseLightness) >> 8));
      stack_colors[i] = Mix(base_color, {0xff, 0xff, 0xff}, lightness);
      // printf("\x1b[38;2;%d;%d;%dmHello %zu\x1b[0m\n", stack_colors_[i].r,
      // stack_colors_[i].g, stack_colors_[i].b, i);
    }
  }
}

ConsoleInterceptor::ThreadLocalState::~ThreadLocalState() = default;

// static
void ConsoleInterceptor::Register() {
  perfetto::protos::gen::InterceptorDescriptor desc;
  desc.set_name("console");
  Interceptor<ConsoleInterceptor>::Register(desc);
}

void ConsoleInterceptor::OnSetup(const SetupArgs&) {
  output_fd_ = open("/dev/stdout", O_WRONLY | O_TRUNC);
}

void ConsoleInterceptor::OnStart(const StartArgs&) {
  start_time_ns_ = internal::TrackEventInternal::GetTimeNs();
}

void ConsoleInterceptor::OnStop(const StopArgs&) {
  close(output_fd_);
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
  std::string name;
  size_t depth = tls.event_name_stack.size();
  switch (track_event.type()) {
    case protos::pbzero::TrackEvent::TYPE_SLICE_BEGIN:
      name_iid = track_event.name_iid();
      if (track_event.has_track_uuid()) {
        if (auto self = context.GetInterceptorLocked()) {
          self->tracks_[track_event.track_uuid()].event_name_stack.push_back(
              tls.event_names[name_iid]);
        }
      } else {
        tls.event_name_stack.push_back(name_iid);
      }
      break;
    case protos::pbzero::TrackEvent::TYPE_SLICE_END:
      if (!tls.event_name_stack.empty()) {
        if (track_event.has_track_uuid()) {
          if (auto self = context.GetInterceptorLocked()) {
            name =
                self->tracks_[track_event.track_uuid()].event_name_stack.back();
            self->tracks_[track_event.track_uuid()].event_name_stack.pop_back();
          }
        } else {
          name_iid = tls.event_name_stack.back();
          tls.event_name_stack.pop_back();
          depth--;
        }
      }
      break;
    case protos::pbzero::TrackEvent::TYPE_INSTANT:
      name_iid = track_event.name_iid();
      break;
    case protos::pbzero::TrackEvent::TYPE_COUNTER:
    case protos::pbzero::TrackEvent::TYPE_UNSPECIFIED:
      // TODO(skyostil): Support counters.
      return;
  }
  if (!name_iid && name.empty())
    return;

  // TODO(skyostil): It would be nice if the TLS constructor got a locked
  // pointer to the interceptor instance.
  if (!tls.start_time_ns) {
    if (auto self = context.GetInterceptorLocked()) {
      tls.start_time_ns = self->start_time_ns_;
    }
  }

  // TODO(skyostil): Support incremental time.
  uint64_t timestamp = packet.timestamp() - tls.start_time_ns;
  printf(RGB_SET "[%7.3lf] ", kAmbientColor.r, kAmbientColor.g, kAmbientColor.b,
         static_cast<double>(timestamp) / 1e9);
  printf("%s ", tls.message_prefix_.data());
  for (size_t i = 0; i < depth; i++) {
    printf("-  ");
  }

  base::Hash hash;
  if (name_iid) {
    hash.Update(tls.event_names[name_iid].data(),
                tls.event_names[name_iid].size());
  } else {
    hash.Update(name.data(), name.size());
  }

  auto slice_color = HueToRGB(hash.digest() % kMaxHue);
  slice_color = Mix(slice_color, kWhiteColor, kBaseLightness);
  if (track_event.type() == protos::pbzero::TrackEvent::TYPE_SLICE_END) {
    printf(RGB_SET "} ", kAmbientColor.r, kAmbientColor.g, kAmbientColor.b);
  }
  printf(RGB_SET "%s" RGB_RESET, slice_color.r, slice_color.g, slice_color.b,
         name_iid ? tls.event_names[name_iid].c_str() : name.c_str());
  if (track_event.type() == protos::pbzero::TrackEvent::TYPE_SLICE_BEGIN) {
    printf(RGB_SET " {" RGB_RESET, kAmbientColor.r, kAmbientColor.g,
           kAmbientColor.b);
  }
  printf("\n");
}

}  // namespace perfetto
