#include "src/tracing/service/task_runner_wrapper.h"

#include "perfetto/base/task_runner.h"

namespace perfetto {

TaskRunnerWrapper::TaskRunnerWrapper(base::TaskRunner* task_runner)
    : task_runner_(task_runner), destroyed_(std::make_shared<bool>(false)) {}

TaskRunnerWrapper::~TaskRunnerWrapper() {
  *destroyed_ = true;
}

void TaskRunnerWrapper::PostTask(std::function<void()> f) {
  task_runner_->PostTask([destroyed = destroyed_, f]() {
    if (*destroyed) {
      return;
    }
    f();
  });
}

void TaskRunnerWrapper::PostDelayedTask(std::function<void()> f,
                                        uint32_t delay_ms) {
  task_runner_->PostDelayedTask(
      [destroyed = destroyed_, f]() {
        if (*destroyed) {
          return;
        }
        f();
      },
      delay_ms);
}

}  // namespace perfetto
