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

#ifndef INCLUDE_PERFETTO_EXT_TRACING_IPC_SHARED_MEMORY_TRANSPORT_H_
#define INCLUDE_PERFETTO_EXT_TRACING_IPC_SHARED_MEMORY_TRANSPORT_H_

#include "perfetto/base/export.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/ext/ipc/shared_memory_transport.h"
#include "perfetto/ext/tracing/core/shared_memory.h"

#include <deque>
#include <functional>
#include <memory>

namespace perfetto {
namespace ipc {

// Interface for asynchronously receiving shared memory regions from
// 
class SharedMemoryTransport {
 public:
  explicit SharedMemoryTransport(base::TaskRunner* task_runner);
  ~SharedMemoryTransport();

  base::WeakPtr<SharedMemoryTransport> GetWeakPtr();

  // Returns a shared memory buffer if one has been received.
  // Returns nullptr if no buffer is yet available. The caller should use
  // AwaitSharedMemory() to asynchronously wait until a shared memory region
  // is received.
  std::unique_ptr<SharedMemory> TakeSharedMemory();

  // Invokes |callback| asynchronously when a shared memory buffer is ready
  // to be taken.
  bool AwaitSharedMemoryAvailabile(std::function<void()> callback);

  // Called by the embedder when a shared memory region is received from
  // the transport. If there is a pending GetSharedMemory() call, then |shmem|
  // is provided to the caller immediately. Otherwise |shmem| is buffered for a
  // future call to GetSharedMemory().
  void ProvideSharedMemory(std::unique_ptr<SharedMemory> shmem);

 private:
  base::WeakPtrFactory<SharedMemoryTransport> weak_factory_;
  base::TaskRunner* task_runner_;
  std::unique_ptr<SharedMemory> received_shmem_;
  bool has_pending_callback_ = false;
  GetSharedMemoryCallback pending_callback_;
};

}  // namespace ipc
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACING_IPC_SHARED_MEMORY_TRANSPORT_H_
