#ifndef SRC_TRACING_SERVICE_CLOCK_H_
#define SRC_TRACING_SERVICE_CLOCK_H_

#include "perfetto/base/time.h"

namespace perfetto::tracing_service {

class Clock {
 public:
  virtual ~Clock();
  virtual base::TimeNanos GetBootTimeNs() = 0;
  virtual base::TimeNanos GetWallTimeNs() = 0;

  base::TimeMillis GetBootTimeMs() {
    return std::chrono::duration_cast<base::TimeMillis>(GetBootTimeNs());
  }
  base::TimeMillis GetWallTimeMs() {
    return std::chrono::duration_cast<base::TimeMillis>(GetWallTimeNs());
  }

  base::TimeSeconds GetBootTimeS() {
    return std::chrono::duration_cast<base::TimeSeconds>(GetBootTimeNs());
  }
  base::TimeSeconds GetWallTimeS() {
    return std::chrono::duration_cast<base::TimeSeconds>(GetWallTimeNs());
  }
};

class ClockImpl : public Clock {
 public:
  ~ClockImpl() override;
  base::TimeNanos GetBootTimeNs() override;
  base::TimeNanos GetWallTimeNs() override;
};

}  // namespace perfetto::tracing_service

#endif  // SRC_TRACING_SERVICE_CLOCK_H_
