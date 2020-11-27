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
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/tracing/internal/track_event_internal.h"

#include "protos/perfetto/common/interceptor_descriptor.gen.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "protos/perfetto/trace/trace_packet_defaults.pbzero.h"
#include "protos/perfetto/trace/track_event/process_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/thread_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/track_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/track_event.pbzero.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace perfetto {

// sRGB color.
struct ConsoleColor {
  uint8_t r;
  uint8_t g;
  uint8_t b;
};

namespace {

// Google Turbo colormap.
constexpr std::array<ConsoleColor, 16> kTurboColors = {
    ConsoleColor{0x30, 0x12, 0x3b}, ConsoleColor{0x40, 0x40, 0xa1},
    ConsoleColor{0x46, 0x6b, 0xe3}, ConsoleColor{0x41, 0x93, 0xfe},
    ConsoleColor{0x28, 0xbb, 0xeb}, ConsoleColor{0x17, 0xdc, 0xc2},
    ConsoleColor{0x32, 0xf1, 0x97}, ConsoleColor{0x6d, 0xfd, 0x62},
    ConsoleColor{0xa4, 0xfc, 0x3b}, ConsoleColor{0xcd, 0xeb, 0x34},
    ConsoleColor{0xed, 0xcf, 0x39}, ConsoleColor{0xfd, 0xab, 0x33},
    ConsoleColor{0xfa, 0x7d, 0x20}, ConsoleColor{0xea, 0x50, 0x0d},
    ConsoleColor{0xd0, 0x2f, 0x04}, ConsoleColor{0xa9, 0x15, 0x01},
};

constexpr size_t kHueBits = 4;
constexpr uint32_t kMaxHue = kTurboColors.size() << kHueBits;
constexpr uint8_t kLightness = 128u;
constexpr ConsoleColor kWhiteColor{0xff, 0xff, 0xff};

const char kDim[] = "\x1b[90m";
const char kDefault[] = "\x1b[39m";
const char kReset[] = "\x1b[0m";

#define FMT_RGB_SET "\x1b[38;2;%d;%d;%dm"
#define FMT_RGB_SET_BG "\x1b[48;2;%d;%d;%dm"

ConsoleColor Mix(ConsoleColor a, ConsoleColor b, uint8_t ratio) {
  return {
      static_cast<uint8_t>(a.r + (((b.r - a.r) * ratio) >> 8)),
      static_cast<uint8_t>(a.g + (((b.g - a.g) * ratio) >> 8)),
      static_cast<uint8_t>(a.b + (((b.b - a.b) * ratio) >> 8)),
  };
}

ConsoleColor HueToRGB(uint32_t hue) {
  PERFETTO_DCHECK(hue < kMaxHue);
  uint32_t c1 = hue >> kHueBits;
  uint32_t c2 =
      std::min(static_cast<uint32_t>(kTurboColors.size() - 1), c1 + 1u);
  uint32_t ratio = hue & ((1 << kHueBits) - 1);
  return Mix(kTurboColors[c1], kTurboColors[c2],
             static_cast<uint8_t>(ratio | (ratio << kHueBits)));
}

uint32_t CounterToHue(uint32_t counter) {
  // We split the hue space into 8 segments, reversing the order of bits so
  // successive counter values will be far from each other.
  uint32_t reversed =
      ((counter & 0x7) >> 2) | ((counter & 0x3)) | ((counter & 0x1) << 2);
  return reversed * kMaxHue / 8;
}

}  // namespace

ConsoleInterceptor::~ConsoleInterceptor() = default;

ConsoleInterceptor::ThreadLocalState::ThreadLocalState() {
  /*
    for (uint32_t c = 0; c < 16; c++) {
      auto v = Mix(HueToRGB(CounterToHue(c)), kWhiteColor, 64);
      printf(FMT_RGB_SET "%d\n", v.r, v.g, v.b, c);
    }

    for (uint32_t c = 0; c < kMaxHue; c += 1) {
      auto v = Mix(HueToRGB(c), kWhiteColor, 0);
      printf(FMT_RGB_SET "=== %d\n", v.r, v.g, v.b, c);
    }
  */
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
  // A helper for getting a locked handle to the interceptor instance. When the
  // handle is retrieved for the first time, it is cached (and kept locked)
  // until we return from OnTracePacket. This avoids having to lock the instance
  // multiple times per invocation.
  base::Optional<SelfHandle> locked_self;
  auto self = [&]() -> SelfHandle& {
    if (locked_self.has_value())
      return locked_self.value();
    locked_self =
        base::make_optional<SelfHandle>(context.GetInterceptorLocked());
    return locked_self.value();
  };

  auto contiguous_data = context.GetContiguousData();
  perfetto::protos::pbzero::TracePacket::Decoder packet(contiguous_data.data,
                                                        contiguous_data.size);
  UpdateInternedState(context, self, packet);

  if (!packet.has_track_event())
    return;
  perfetto::protos::pbzero::TrackEvent::Decoder track_event(
      packet.track_event());

  // TODO(skyostil): It would be nice if the TLS constructor got a locked
  // pointer to the interceptor instance.
  auto& tls = context.GetThreadLocalState();
  if (!tls.start_time_ns && self()) {
    tls.start_time_ns = self()->start_time_ns_;
  }

  // TODO(skyostil): Support incremental timestamps.
  uint64_t timestamp = packet.timestamp() - tls.start_time_ns;

  Track* track = &tls.track;
  if (track_event.has_track_uuid() && self()) {
    track = &self()->tracks_[track_event.track_uuid()];
  }

  // We only log the first category of each event.
  protozero::ConstChars category{};
  uint64_t category_iid = 0;
  if (auto iid_it = track_event.category_iids()) {
    category_iid = *iid_it;
    category.data = tls.event_categories[category_iid].data();
    category.size = tls.event_categories[category_iid].size();
  } else if (auto cat_it = track_event.categories()) {
    category.data = reinterpret_cast<const char*>(cat_it->data());
    category.size = cat_it->size();
  }

  protozero::ConstChars name{};
  uint64_t name_iid = track_event.name_iid();
  uint64_t name_hash = 0;
  uint64_t duration = 0;
  if (name_iid) {
    name.data = tls.event_names[name_iid].data();
    name.size = tls.event_names[name_iid].size();
  } else if (track_event.has_name()) {
    name.data = track_event.name().data;
    name.size = track_event.name().size;
  }

  if (name.data) {
    base::Hash hash;
    hash.Update(name.data, name.size);
    name_hash = hash.digest();
  }

  size_t depth = track->stack.size();
  switch (track_event.type()) {
    case protos::pbzero::TrackEvent::TYPE_SLICE_BEGIN: {
      StackFrame frame;
      frame.timestamp = timestamp;
      frame.name_hash = name_hash;
      if (track_event.has_track_uuid()) {
        frame.name = name.ToStdString();
        frame.category = category.ToStdString();
      } else {
        frame.name_iid = name_iid;
        frame.category_iid = category_iid;
      }
      track->stack.push_back(std::move(frame));
      break;
    }
    case protos::pbzero::TrackEvent::TYPE_SLICE_END:
      if (!track->stack.empty()) {
        const auto& prev_frame = track->stack.back();
        if (prev_frame.name_iid) {
          name.data = tls.event_names[prev_frame.name_iid].data();
          name.size = tls.event_names[prev_frame.name_iid].size();
        } else {
          name.data = prev_frame.name.data();
          name.size = prev_frame.name.size();
        }
        name_hash = prev_frame.name_hash;
        if (prev_frame.category_iid) {
          category.data = tls.event_categories[prev_frame.category_iid].data();
          category.size = tls.event_categories[prev_frame.category_iid].size();
        } else {
          category.data = prev_frame.category.data();
          category.size = prev_frame.category.size();
        }
        duration = timestamp - prev_frame.timestamp;
        depth--;
      }
      break;
    case protos::pbzero::TrackEvent::TYPE_INSTANT:
      break;
    case protos::pbzero::TrackEvent::TYPE_COUNTER:
    case protos::pbzero::TrackEvent::TYPE_UNSPECIFIED:
      // TODO(skyostil): Support counters.
      return;
  }

  // Print timestamp and track identifier.
  printf("%s[%7.3lf] %s", kDim, static_cast<double>(timestamp) / 1e9,
         track->message_prefix.data());

  // Print category.
  printf("%-5.*s ", std::min(5, static_cast<int>(category.size)),
         category.data);

  // Print stack depth.
  for (size_t i = 0; i < depth; i++) {
    printf("-  ");
  }

  // Print slice name.
  auto slice_color = HueToRGB(name_hash % kMaxHue);
  auto highlight_color = Mix(slice_color, kWhiteColor, kLightness);
  if (track_event.type() == protos::pbzero::TrackEvent::TYPE_SLICE_END) {
    printf("%s} ", kDefault);
  }
  printf(FMT_RGB_SET "%.*s%s", highlight_color.r, highlight_color.g,
         highlight_color.b, static_cast<int>(name.size), name.data, kReset);
  if (track_event.type() == protos::pbzero::TrackEvent::TYPE_SLICE_BEGIN) {
    printf("%s {", kDefault);
  }

  // Print annotations.
  if (track_event.has_debug_annotations()) {
    PrintAnnotations(context, track_event, slice_color, highlight_color);
  }

  // TODO(skyostil): Print typed arguments.

  // Print duration for longer events.
  constexpr uint64_t kNsPerMillisecond = 1000000u;
  if (duration >= 10 * kNsPerMillisecond) {
    printf("%s +%lums%s", kDim, duration / kNsPerMillisecond, kReset);
  }
  printf("%s\n", kReset);

  if (track_event.type() == protos::pbzero::TrackEvent::TYPE_SLICE_END)
    track->stack.pop_back();
}

// static
void ConsoleInterceptor::UpdateInternedState(
    InterceptorContext& context,
    const std::function<SelfHandle&()>& self,
    protos::pbzero::TracePacket::Decoder& packet) {
  auto& tls = context.GetThreadLocalState();
  if (packet.sequence_flags() &
      perfetto::protos::pbzero::TracePacket::SEQ_INCREMENTAL_STATE_CLEARED) {
    tls.event_names.clear();
    tls.event_categories.clear();
    tls.debug_annotation_names.clear();
  }
  if (packet.has_interned_data()) {
    perfetto::protos::pbzero::InternedData::Decoder interned_data(
        packet.interned_data());
    for (auto it = interned_data.event_names(); it; it++) {
      perfetto::protos::pbzero::EventName::Decoder entry(*it);
      tls.event_names[entry.iid()] = entry.name().ToStdString();
    }
    for (auto it = interned_data.event_categories(); it; it++) {
      perfetto::protos::pbzero::EventCategory::Decoder entry(*it);
      tls.event_categories[entry.iid()] = entry.name().ToStdString();
    }
    for (auto it = interned_data.debug_annotation_names(); it; it++) {
      perfetto::protos::pbzero::DebugAnnotationName::Decoder entry(*it);
      tls.debug_annotation_names[entry.iid()] = entry.name().ToStdString();
    }
  }
  if (packet.has_trace_packet_defaults()) {
    perfetto::protos::pbzero::TracePacketDefaults::Decoder defaults(
        packet.trace_packet_defaults());
    if (defaults.has_track_event_defaults()) {
      perfetto::protos::pbzero::TrackEventDefaults::Decoder
          track_event_defaults(defaults.track_event_defaults());
      tls.track.uuid = track_event_defaults.track_uuid();
    }
  }
  if (packet.has_track_descriptor()) {
    perfetto::protos::pbzero::TrackDescriptor::Decoder track_descriptor(
        packet.track_descriptor());
    auto& track = self()->tracks_[track_descriptor.uuid()];
    if (!track.index)
      track.index = static_cast<uint32_t>(self()->tracks_.size() + 1);
    track.uuid = track_descriptor.uuid();

    std::string name = track_descriptor.name().ToStdString();
    int64_t pid = 0;
    int64_t tid = 0;
    if (track_descriptor.has_process()) {
      perfetto::protos::pbzero::ProcessDescriptor::Decoder process(
          track_descriptor.process());
      pid = process.pid();
      if (name.empty())
        name = process.process_name().ToStdString();
    } else if (track_descriptor.has_thread()) {
      perfetto::protos::pbzero::ThreadDescriptor::Decoder thread(
          track_descriptor.thread());
      pid = thread.pid();
      tid = thread.tid();
      if (name.empty())
        name = thread.thread_name().ToStdString();
    }

    auto track_color = HueToRGB(CounterToHue(track.index));
    std::array<char, 16> title;
    if (!name.empty()) {
      snprintf(title.data(), title.size(), "%s", name.c_str());
    } else if (pid && tid) {
      snprintf(title.data(), title.size(), "%" PRId64 ":%" PRId64, pid, tid);
    } else if (pid) {
      snprintf(title.data(), title.size(), "%" PRId64, pid);
    } else {
      snprintf(title.data(), title.size(), "%" PRIu64, track.uuid);
    }
    int title_width = static_cast<int>(title.size());
    snprintf(track.message_prefix.data(), track.message_prefix.size(),
             FMT_RGB_SET_BG " %s%s %-*.*s", track_color.r, track_color.g,
             track_color.b, kReset, kDim, title_width, title_width,
             title.data());

    // Mirrors properties to the default track of the current thread. Note that
    // this does not catch updates from other threads.
    if (track.uuid == tls.track.uuid) {
      tls.track.index = track.index;
      tls.track.message_prefix = track.message_prefix;
    }
  }
}

// static
void ConsoleInterceptor::PrintAnnotations(
    InterceptorContext& context,
    protos::pbzero::TrackEvent_Decoder& track_event,
    const ConsoleColor& slice_color,
    const ConsoleColor& highlight_color) {
  auto& tls = context.GetThreadLocalState();

  printf(FMT_RGB_SET "(", slice_color.r, slice_color.g, slice_color.b);
  bool is_first = true;
  for (auto it = track_event.debug_annotations(); it; it++) {
    perfetto::protos::pbzero::DebugAnnotation::Decoder annotation(*it);
    protozero::ConstChars name{};
    if (annotation.name_iid()) {
      name.data = tls.debug_annotation_names[annotation.name_iid()].data();
      name.size = tls.debug_annotation_names[annotation.name_iid()].size();
    } else if (annotation.has_name()) {
      name.data = annotation.name().data;
      name.size = annotation.name().size;
    }
    printf(FMT_RGB_SET, slice_color.r, slice_color.g, slice_color.b);
    if (!is_first)
      printf(", ");
    printf("%.*s:" FMT_RGB_SET, static_cast<int>(name.size), name.data,
           highlight_color.r, highlight_color.g, highlight_color.b);
    if (annotation.has_bool_value()) {
      printf("%s", annotation.bool_value() ? "true" : "false");
    } else if (annotation.has_uint_value()) {
      printf("%lu", annotation.uint_value());
    } else if (annotation.has_int_value()) {
      printf("%ld", annotation.int_value());
    } else if (annotation.has_double_value()) {
      printf("%f", annotation.double_value());
    } else if (annotation.has_string_value()) {
      printf("%.*s", static_cast<int>(annotation.string_value().size),
             annotation.string_value().data);
    } else if (annotation.has_pointer_value()) {
      printf("%p", reinterpret_cast<void*>(annotation.pointer_value()));
    } else if (annotation.has_nested_value()) {
      perfetto::protos::pbzero::DebugAnnotation::NestedValue::Decoder value(
          annotation.nested_value());
      PrintNestedValue(value);
    } else if (annotation.has_legacy_json_value()) {
      printf("%.*s", static_cast<int>(annotation.legacy_json_value().size),
             annotation.legacy_json_value().data);
    }
    is_first = false;
  }
  printf(FMT_RGB_SET ")", slice_color.r, slice_color.g, slice_color.b);
}

// static
void ConsoleInterceptor::PrintNestedValue(
    const perfetto::protos::pbzero::DebugAnnotation::NestedValue::Decoder&
        value) {
  if (value.nested_type() ==
      protos::pbzero::DebugAnnotation::NestedValue::DICT) {
    printf("{");
    auto key_it = value.dict_keys();
    auto value_it = value.dict_values();
    bool is_first = true;
    while (key_it && value_it) {
      auto key = *key_it++;
      if (!is_first)
        printf(", ");
      printf("%.*s:", static_cast<int>(key.size), key.data);
      perfetto::protos::pbzero::DebugAnnotation::NestedValue::Decoder
          dict_value(*value_it++);
      PrintNestedValue(dict_value);
      is_first = false;
    }
    printf("}");
    return;
  }
  if (value.nested_type() ==
      protos::pbzero::DebugAnnotation::NestedValue::ARRAY) {
    printf("[");
    bool is_first = true;
    for (auto it = value.array_values(); it; it++) {
      if (!is_first)
        printf(", ");
      perfetto::protos::pbzero::DebugAnnotation::NestedValue::Decoder
          array_value(*it);
      PrintNestedValue(array_value);
      is_first = false;
    }
    printf("]");
    return;
  }
  if (value.has_int_value()) {
    printf("%ld", value.int_value());
  } else if (value.has_double_value()) {
    printf("%f", value.double_value());
  } else if (value.has_bool_value()) {
    printf("%s", value.bool_value() ? "true" : "false");
  } else if (value.has_string_value()) {
    printf("%.*s", static_cast<int>(value.string_value().size),
           value.string_value().data);
  }
};

}  // namespace perfetto
