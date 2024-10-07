#include "src/tracing/service/clock.h"

namespace perfetto::tracing_service {

Clock::~Clock() = default;

ClockImpl::~ClockImpl() = default;

base::TimeNanos ClockImpl::GetBootTimeNs() {
  return base::GetBootTimeNs();
}

base::TimeNanos ClockImpl::GetWallTimeNs() {
  return base::GetWallTimeNs();
}

}  // namespace perfetto::tracing_service
