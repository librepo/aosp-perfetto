/*
 * Copyright (C) 202 The Android Open Source Project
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

#include "src/trace_processor/importers/art_hprof/art_hprof_parser_impl.h"

#include <cstdint>

#include "src/trace_processor/importers/art_hprof/art_hprof_event.h"
#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/stack_profile_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/types/variadic.h"

namespace perfetto::trace_processor::art_hprof {

ArtHprofParserImpl::ArtHprofParserImpl(TraceProcessorContext* context)
    : context_(context) {}

ArtHprofParserImpl::~ArtHprofParserImpl() = default;

void ArtHprofParserImpl::ParseArtHprofEvent([[maybe_unused]] int64_t ts, ArtHprofEvent e) {
  switch (e.action_) {
    case ArtHprofEvent::kClass: {
      [[maybe_unused]] const HeapGraphClass& cls = std::get<HeapGraphClass>(e.data);
      // Process class data
      break;
    }
    case ArtHprofEvent::kObject: {
        [[maybe_unused]] const HeapGraphObject& obj = std::get<HeapGraphObject>(e.data);
      // Process object data
      break;
    }
    case ArtHprofEvent::kReference: {
              [[maybe_unused]] const HeapGraphReference& ref = std::get<HeapGraphReference>(e.data);
      // Process reference data
      break;
    }
  }
}

}  // namespace perfetto::trace_processor::art_hprof
