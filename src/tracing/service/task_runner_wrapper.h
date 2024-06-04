#ifndef SRC_TRACING_SERVICE_TASK_RUNNER_WRAPPER_H_
#define SRC_TRACING_SERVICE_TASK_RUNNER_WRAPPER_H_

#include <functional>
#include <memory>

namespace perfetto {

namespace base {
class TaskRunner;
}

// This is a wrapper around a `base::TaskRunner*`. When the object is destroyed,
// all posted tasks will become noops.
//
// A class that embeds a TaskRunnerWrapper can safely capture `this` on the
// posted tasks.
class TaskRunnerWrapper {
 public:
  explicit TaskRunnerWrapper(base::TaskRunner* task_runner);
  ~TaskRunnerWrapper();
  base::TaskRunner* task_runner() const { return task_runner_; }
  const std::shared_ptr<bool>& destroyed() const { return destroyed_; }

  void PostTask(std::function<void()> f);
  void PostDelayedTask(std::function<void()> f, uint32_t delay_ms);

 private:
  base::TaskRunner* const task_runner_;
  std::shared_ptr<bool> destroyed_;
};

}  // namespace perfetto

#endif  // SRC_TRACING_SERVICE_TASK_RUNNER_WRAPPER_H_
