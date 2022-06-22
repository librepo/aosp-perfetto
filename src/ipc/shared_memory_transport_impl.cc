/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include "perfetto/base/logging.h"
#include "perfetto/ext/ipc/shared_memory_transport.h"

namespace perfetto {
namespace ipc {

SharedMemoryTransport::SharedMemoryTransport(base::TaskRunner* task_runner)
    : weak_factory_(this), task_runner_(task_runner) {
  PERFETTO_DCHECK(task_runner_);
}

SharedMemoryTransport::~SharedMemoryTransport() = default;

base::WeakPtr<SharedMemoryTransport> SharedMemoryTransport::GetWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

void SharedMemoryTransport::TakeSharedMemory(GetSharedMemoryCallback callback) {
  PERFETTO_DCHECK(!has_pending_callback_);

  if (received_shmem_) {
    task_runner_->PostTask(std::bind(callback, received_shmem_.release()));
    return;
  }

  has_pending_callback_ = true;
  pending_callback_ = callback;
}

void SharedMemoryTransport::ProvideSharedMemory(
    std::unique_ptr<SharedMemory> shmem) {
  if (has_pending_callback_) {
    pending_callback_(shmem.release());
    has_pending_callback_ = false;
  } else {
    received_shmem_ = std::move(shmem);
  }
}

}  // namespace ipc
}  // namespace perfetto
