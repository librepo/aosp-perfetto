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

#include "src/trace_processor/base/metatrace.h"

namespace perfetto {
namespace trace_processor {
namespace metatrace {

bool g_enabled = false;

void Enable() {
  g_enabled = true;
}

void Disable() {
  g_enabled = false;
}

RingBuffer::RingBuffer() : data_{} {
  static_assert((kCapacity & (kCapacity - 1)) == 0,
                "Capacity should be a power of 2");
}

}  // namespace metatrace
}  // namespace trace_processor
}  // namespace perfetto
