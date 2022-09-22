#include "src/trace_processor/importers/proto/active_processes_tracker.h"

namespace perfetto {
namespace trace_processor {

std::vector<ProcessWithDataLoss>
ActiveProcessesTracker::GetProcessesWithDataLoss() const {
  return {};
}

}  // namespace trace_processor
}  // namespace perfetto
