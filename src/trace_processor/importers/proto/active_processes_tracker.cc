#include "src/trace_processor/importers/proto/active_processes_tracker.h"

namespace perfetto {
namespace trace_processor {

// TODO(kraskevich): Write unit tests.
std::vector<ProcessWithDataLoss>
ActiveProcessesTracker::GetProcessesWithDataLoss() const {
  // 0.2 seconds tolerance.
  constexpr int64_t kMaxTimestampDiff = 200 * 1000;
  std::vector<ProcessWithDataLoss> processes_with_data_loss;
  for (auto it = process_data_.GetIterator(); it; ++it) {
    int32_t pid = it.key();
    const auto& process_data = it.value();
    base::Optional<int64_t> last_loss_moment;
    base::Optional<int64_t> next_no_loss_moment;
    for (int64_t metadata_ts : process_data.metadata_timestamps) {
      auto descriptor_it = process_data.descriptor_timestamps.lower_bound(
          metadata_ts - kMaxTimestampDiff);
      if (descriptor_it != process_data.descriptor_timestamps.end()) {
        if (*descriptor_it <= metadata_ts + kMaxTimestampDiff) {
          // Do nothing - there's a matching descriptor.
        } else {
          // There's no matching descriptor, but there's a descriptor at some
          // point in the future.
          last_loss_moment = metadata_ts;
          next_no_loss_moment = *descriptor_it;
        }
      } else {
        last_loss_moment = metadata_ts;
        next_no_loss_moment = base::nullopt;
      }
    }
    // If there were no loss moments, the process has no missing data.
    // Otherwise, it may be reliable from some later point in time.
    if (last_loss_moment) {
      processes_with_data_loss.push_back({pid, next_no_loss_moment});
    }
  }
  return processes_with_data_loss;
}

}  // namespace trace_processor
}  // namespace perfetto
