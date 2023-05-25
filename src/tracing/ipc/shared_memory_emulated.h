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

#ifndef SRC_TRACING_IPC_SHARED_MEMORY_EMULATED_H_
#define SRC_TRACING_IPC_SHARED_MEMORY_EMULATED_H_

#include <memory>

#include "perfetto/ext/base/paged_memory.h"
#include "perfetto/ext/tracing/core/shared_memory.h"

namespace perfetto {

// An implementation of the ShareMemory interface that allocates memory that can
// only be shared intra-process.
class InProcessSharedMemory : public SharedMemory {
 public:
  // Default ctor used for intra-process shmem between a producer and the
  // service.
  explicit InProcessSharedMemory(size_t size)
      : mem_(base::PagedMemory::Allocate(size)) {}
  ~InProcessSharedMemory() override;

  static std::unique_ptr<InProcessSharedMemory> Create(
      size_t size = GetDefaultSize()) {
    return std::make_unique<InProcessSharedMemory>(size);
  }

  // SharedMemory implementation.
  void* start() const override { return mem_.Get(); }
  size_t size() const override { return mem_.size(); }
  bool use_shmem_emulation() const override { return false; }

  class Factory : public SharedMemory::Factory {
   public:
    ~Factory() override;
    std::unique_ptr<SharedMemory> CreateSharedMemory(size_t size) override {
      return InProcessSharedMemory::Create(size);
    }
  };

 protected:
  static constexpr size_t GetDefaultSize() {
    return static_cast<size_t>(128 * 1024);
  }

 private:
  base::PagedMemory mem_;
};

// A specialized InProcessSharedMemory that requires the shared memory ABI to
// run in the emulation mode.
class SharedMemoryEmulated : public InProcessSharedMemory {
 public:
  explicit SharedMemoryEmulated(size_t size) : InProcessSharedMemory(size) {}
  ~SharedMemoryEmulated() override;

  static std::unique_ptr<SharedMemoryEmulated> Create(
      size_t size = GetDefaultSize()) {
    return std::make_unique<SharedMemoryEmulated>(size);
  }

  bool use_shmem_emulation() const override {
    // Tells the user (arbiter & abi) to enable shmem emulation.
    return true;
  }

  class Factory : public SharedMemory::Factory {
   public:
    ~Factory() override;
    std::unique_ptr<SharedMemory> CreateSharedMemory(size_t size) override {
      return SharedMemoryEmulated::Create(size);
    }
  };
};

}  // namespace perfetto

#endif  // SRC_TRACING_IPC_SHARED_MEMORY_EMULATED_H_
