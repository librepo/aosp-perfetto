#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_INSTRUMENTS_ROW_PARSER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_INSTRUMENTS_ROW_PARSER_H_

#include <map>

#include "src/trace_processor/importers/common/trace_parser.h"
#include "src/trace_processor/importers/common/virtual_memory_mapping.h"
#include "src/trace_processor/importers/instruments/row.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto::trace_processor::instruments_importer {

class RowParser : public InstrumentsRowParser {
 public:
  explicit RowParser(TraceProcessorContext*);
  ~RowParser() override = default;

  void ParseInstrumentsRow(int64_t, instruments_importer::Row) override;

 private:
  TraceProcessorContext* context_;

  std::map<Frame*, FrameId> frame_to_frame_id_;
  std::map<Binary*, VirtualMemoryMapping*> binary_to_mapping_;

  struct CallsiteNode {
    CallsiteId callsite_id;
    std::map<FrameId, CallsiteNode> next_frame;
  };
  std::map<FrameId, CallsiteNode> top_frames;
};

}  // namespace perfetto::trace_processor::instruments_importer

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_INSTRUMENTS_ROW_PARSER_H_
