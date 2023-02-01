/*
 * Copyright (C) 2023 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_SORTER_SORTER_COMMON_H_
#define SRC_TRACE_PROCESSOR_SORTER_SORTER_COMMON_H_

#include <stdint.h>
#include <type_traits>
#include "src/trace_processor/util/bump_allocator.h"

namespace perfetto {
namespace trace_processor {

struct TimestampedEvent {
  enum class Type : uint8_t {
    kFtraceEvent,
    kTracePacket,
    kInlineSchedSwitch,
    kInlineSchedWaking,
    kJsonValue,
    kFuchsiaRecord,
    kTrackEvent,
    kSystraceLine,
    kMax = kSystraceLine,
  };

  // Number of bits required to store the max element in |Type|.
  static constexpr uint32_t kMaxTypeBits = 4;
  static_assert(static_cast<uint8_t>(Type::kMax) <= (1 << kMaxTypeBits),
                "Max type must fit in ");

  // Number of bits available to store the variant.
  static constexpr uint8_t kVariantBits = 32 - kMaxTypeBits;
  static constexpr uint32_t kMaxVariantValue = (1u << kVariantBits) - 1;

  // The timestamp of this event.
  int64_t ts;

  // The AllocId of this tokenized object corresponding to this event.
  uint32_t alloc_id;

  // The type of this event.
  Type event_type : kMaxTypeBits;

  // Semantics depend on |event_type|. See TokenizedObjectStore for usage.
  uint32_t variant : kVariantBits;

  // For std::lower_bound().
  static inline bool Compare(const TimestampedEvent& x, int64_t ts) {
    return x.ts < ts;
  }

  // For std::sort().
  inline bool operator<(const TimestampedEvent& desc) const {
    return ts < desc.ts || (ts == desc.ts && alloc_id < desc.alloc_id);
  }
};
static_assert(sizeof(TimestampedEvent) <= 16,
              "TimestampedEvent cannot grow beyond 16 bytes");
static_assert(std::is_trivially_copyable<TimestampedEvent>::value,
              "TimestampedEvent must be trivially copyable");
static_assert(std::is_trivially_move_assignable<TimestampedEvent>::value,
              "TimestampedEvent must be trivially move assignable");
static_assert(std::is_trivially_move_constructible<TimestampedEvent>::value,
              "TimestampedEvent must be trivially move constructible");
static_assert(std::is_nothrow_swappable<TimestampedEvent>::value,
              "TimestampedEvent must be trivially swappable");

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SORTER_SORTER_COMMON_H_
