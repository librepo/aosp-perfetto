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

#include "src/trace_processor/importers/etw/etw_descriptors.h"

namespace perfetto {
namespace trace_processor {
namespace {

std::array<EtwMessageDescriptor, 4> descriptors{{
    {nullptr, 0, {}},
    {nullptr, 0, {}},
    {
        "c_switch",
        10,
        {
            {},
            {"new_thread_id", ProtoSchemaType::kUint32},
            {"old_thread_id", ProtoSchemaType::kUint32},
            {"new_thread_priority", ProtoSchemaType::kSint32},
            {"old_thread_priority", ProtoSchemaType::kSint32},
            {"previous_c_state", ProtoSchemaType::kUint32},
            {"old_thread_wait_reason", ProtoSchemaType::kEnum},
            {"old_thread_wait_mode", ProtoSchemaType::kEnum},
            {"old_thread_state", ProtoSchemaType::kEnum},
            {"old_thread_wait_ideal_processor", ProtoSchemaType::kUint32},
            {"uint32 new_thread_wait_time", ProtoSchemaType::kUint32},
        },
    },
    {
        "ready_thread",
        4,
        {
            {},
            {"t_thread_id", ProtoSchemaType::kUint32},
            {"adjust_reason", ProtoSchemaType::kEnum},
            {"adjust_increment", ProtoSchemaType::kSint32},
            {"flag", ProtoSchemaType::kEnum},
        },
    },
}};

}  // namespace

EtwMessageDescriptor* GetEtwMessageDescriptorForId(size_t id) {
  PERFETTO_CHECK(id < descriptors.size());
  return &descriptors[id];
}

size_t GetEtwDescriptorsSize() {
  return descriptors.size();
}
}  // namespace trace_processor
}  // namespace perfetto
