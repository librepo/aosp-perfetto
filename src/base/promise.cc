/*
 * Copyright (C) 2023 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "perfetto/ext/base/promise.h"

namespace perfetto::base {

namespace internal {

// static
void NullDeleter(void* ptr) {
  PERFETTO_CHECK(ptr == nullptr || ptr == reinterpret_cast<void*>(-1));
}

Promise_ControlBlock::Promise_ControlBlock() : result_(EmptyUptr()) {}

Promise_ControlBlock::~Promise_ControlBlock() {
  Reject();
}

void Promise_ControlBlock::Resolve(std::unique_ptr<void, DeleterType> result) {
  std::unique_lock<std::mutex> lock(mutex_);
  if (state_ != State::kUnresolved) {
    // THere are two cases when this can happen:
    // 1. Somebody calls Resolve() more than once. That's a programming error,
    //    DCHECK to signal it.
    // 2. The RAII Promise() object calls Reject when going out-of-scope, even
    //    in case of a Resolve call. Suprpess the DCHECK in that case.
    PERFETTO_DCHECK(result.get() == nullptr);
    return;
  }
  PERFETTO_DCHECK(!result_);
  result_ = std::move(result);
  state_ = kReady;
  if (continuation_.valid()) {
    InvokeContinuationLocked(std::move(lock));
  }
}

void Promise_ControlBlock::RegisterContinuation(
    ContinuationFunction<void*> continuation) {
  std::unique_lock<std::mutex> lock(mutex_);
  switch (state_) {
    case State::kUnresolved:
      PERFETTO_DCHECK(!continuation_.valid());
      continuation_ = std::move(continuation);
      break;
    case State::kReady: {
      PERFETTO_DCHECK(!continuation_.valid());
      continuation_ = std::move(continuation);
      InvokeContinuationLocked(std::move(lock));
      break;
    }
    case State::kReleased:
      PERFETTO_DFATAL("Cannot Then() same Future more than once");
      break;
  }
}

void Promise_ControlBlock::InvokeContinuationLocked(
    std::unique_lock<std::mutex> lock) {
  PERFETTO_DCHECK(lock.owns_lock());
  auto continuation = std::move(continuation_);
  auto result = std::move(result_);
  // continuation_.reset();
  state_ = State::kReleased;
  lock.unlock();
  // continuation(std::move(result));
  continuation(result.release());
}

}  // namespace internal
}  // namespace perfetto::base
