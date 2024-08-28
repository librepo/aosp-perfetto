#include "src/trace_processor/importers/instruments/row_parser.h"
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

  context_->process_tracker->UpdateThreadNameByUtid(
      utid, context_->storage->InternString(base::StringView(row.thread->fmt)),
      ThreadNamePriority::kOther);
  context_->process_tracker->SetProcessNameIfUnset(
      upid, context_->storage->InternString(
                base::StringView(row.thread->process->fmt)));

  std::optional<CallsiteId> parent;
  uint32_t depth = 0;
  std::map<FrameId, CallsiteNode>* next_callsite = &top_frames;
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

    FrameId frame_id;
    auto frame_it = frame_to_frame_id_.find(frame.get());
    if (frame_it != frame_to_frame_id_.end()) {
      frame_id = frame_it->second;
    } else {
      auto mapping_it = binary_to_mapping_.find(frame->binary.get());
      VirtualMemoryMapping* mapping;
      if (mapping_it != binary_to_mapping_.end()) {
        mapping = mapping_it->second;
      } else {
        if (frame->binary == nullptr) {
          mapping = context_->mapping_tracker->GetDummyMapping();
        } else {
          BuildId build_id =
              BuildId::FromHex(base::StringView(frame->binary->uuid));
          mapping = &context_->mapping_tracker->CreateUserMemoryMapping(
              upid,
              {AddressRange(static_cast<uint64_t>(frame->binary->load_addr),
                            static_cast<uint64_t>(frame->binary->max_addr)),
               0, 0, 0, frame->binary->path, build_id});
        }
        binary_to_mapping_.emplace(frame->binary.get(), mapping);
      }

      frame_id = mapping->InternFrame(rel_pc, base::StringView(""));
      frame_to_frame_id_.emplace(frame.get(), frame_id);
    }

    auto callsite_it = next_callsite->find(frame_id);
    if (callsite_it == next_callsite->end()) {
      parent = context_->storage->mutable_stack_profile_callsite_table()
                   ->Insert({depth, parent, frame_id})
                   .id;
      callsite_it =
          next_callsite->emplace(frame_id, CallsiteNode{*parent, {}}).first;
    } else {
      parent = callsite_it->second.callsite_id;
    }
    next_callsite = &callsite_it->second.next_frame;
    depth++;
  }

  context_->storage->mutable_perf_sample_table()->Insert(
      {ts, utid, row.core_id, StringId::Null(), parent});
};

}  // namespace perfetto::trace_processor::instruments_importer
