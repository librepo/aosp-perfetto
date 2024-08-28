#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_INSTRUMENTS_INSTRUMENTS_XML_TOKENIZER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_INSTRUMENTS_INSTRUMENTS_XML_TOKENIZER_H_

#include "perfetto/base/status.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/chunked_trace_reader.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto::trace_processor::instruments_importer {

class InstrumentsXmlTokenizer : public ChunkedTraceReader {
 public:
  explicit InstrumentsXmlTokenizer(TraceProcessorContext*);
  ~InstrumentsXmlTokenizer() override;

  base::Status Parse(TraceBlobView) override;

  [[nodiscard]] base::Status NotifyEndOfFile() override;

 private:
  class Impl;

  class Impl* impl_;
};

}  // namespace perfetto::trace_processor::instruments_importer

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_INSTRUMENTS_INSTRUMENTS_XML_TOKENIZER_H_
