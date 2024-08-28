/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include "src/trace_processor/importers/instruments/row_parser.h"

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/common/mapping_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/stack_profile_tracker.h"
#include "src/trace_processor/importers/instruments/row.h"

namespace perfetto::trace_processor::instruments_importer {

RowParser::RowParser(TraceProcessorContext* context) : context_(context) {}

void RowParser::ParseInstrumentsRow(int64_t ts, instruments_importer::Row row) {
  if (!row.backtrace) {
    return;
  }

  uint32_t tid = static_cast<uint32_t>(row.thread->tid);
  uint32_t pid = static_cast<uint32_t>(row.thread->process->pid);

  UniqueTid utid = context_->process_tracker->UpdateThread(tid, pid);
  UniquePid upid = context_->process_tracker->GetOrCreateProcess(pid);

  // TODO(leszeks): Avoid setting thread/process name if we've already seen this
  // Thread* / Process*.
  context_->process_tracker->UpdateThreadNameByUtid(
      utid, context_->storage->InternString(base::StringView(row.thread->fmt)),
      ThreadNamePriority::kOther);
  context_->process_tracker->SetProcessNameIfUnset(
      upid, context_->storage->InternString(
                base::StringView(row.thread->process->fmt)));

  std::optional<CallsiteId> parent;
  uint32_t depth = 0;
  base::FlatHashMap<FrameId, CallsiteTreeNode>* frame_to_callsite = &top_frames;
  auto leaf = row.backtrace->rend() - 1;
  for (auto it = row.backtrace->rbegin(); it != row.backtrace->rend(); ++it) {
    const std::shared_ptr<Frame>& frame = *it;

    uint64_t rel_pc = static_cast<uint64_t>(frame->addr);
    if (frame->binary) {
      rel_pc -= static_cast<uint64_t>(frame->binary->load_addr);
    }

    // For non-leaf functions, the pc will be after the end of the call. Adjust
    // it to be within the call instruction.
    if (rel_pc != 0 && it != leaf) {
      --rel_pc;
    }

    auto frame_inserted = frame_to_frame_id_.Insert(frame.get(), FrameId{0});
    if (frame_inserted.second) {
      auto mapping_inserted =
          binary_to_mapping_.Insert(frame->binary.get(), nullptr);
      if (mapping_inserted.second) {
        if (frame->binary == nullptr) {
          *mapping_inserted.first =
              context_->mapping_tracker->GetDummyMapping();
        } else {
          BuildId build_id =
              BuildId::FromHex(base::StringView(frame->binary->uuid));
          *mapping_inserted.first =
              &context_->mapping_tracker->CreateUserMemoryMapping(
                  upid,
                  {AddressRange(static_cast<uint64_t>(frame->binary->load_addr),
                                static_cast<uint64_t>(frame->binary->max_addr)),
                   0, 0, 0, frame->binary->path, build_id});
        }
      }
      VirtualMemoryMapping* mapping = *mapping_inserted.first;

      // Intern the frame with no function name -- the symbolizer will annotate
      // frames later.
      *frame_inserted.first =
          mapping->InternFrame(rel_pc, base::StringView(""));
    }
    FrameId frame_id = *frame_inserted.first;

    // Lookup the frame id in the current callsite prefix tree node.
    auto callsite_node_inserted =
        frame_to_callsite->Insert(frame_id, CallsiteTreeNode{});
    if (callsite_node_inserted.second) {
      callsite_node_inserted.first->callsite_id =
          context_->storage->mutable_stack_profile_callsite_table()
              ->Insert({depth, parent, frame_id})
              .id;
    }
    parent = callsite_node_inserted.first->callsite_id;
    frame_to_callsite = &callsite_node_inserted.first->next_frames;
    depth++;
  }

  // TODO(leszeks): This is a table intended for linux-perf samples. These don't
  // map perfectly to instruments samples, e.g. there is no perf session id.
  // Consider adding a new table specifically for instruments samples.
  context_->storage->mutable_perf_sample_table()->Insert(
      {ts, utid, row.core_id, StringId::Null(), parent});
};

}  // namespace perfetto::trace_processor::instruments_importer
