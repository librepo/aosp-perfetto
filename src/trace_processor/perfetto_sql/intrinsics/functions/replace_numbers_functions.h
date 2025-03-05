#ifndef SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_FUNCTIONS_REPLACE_NUMBERS_FUNCTIONS_H_
#define SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_FUNCTIONS_REPLACE_NUMBERS_FUNCTIONS_H_

#include <sqlite3.h>
#include <cstddef>
#include <cstdint>

#include "perfetto/base/status.h"

namespace perfetto {
namespace trace_processor {

class PerfettoSqlEngine;
class TraceProcessorContext;

// TODO
base::Status RegisterReplaceNumbersFunctions(PerfettoSqlEngine* engine,
                                             TraceProcessorContext* context);

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_FUNCTIONS_REPLACE_NUMBERS_FUNCTIONS_H_
