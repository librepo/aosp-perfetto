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

#ifndef SRC_TRACING_IPC_SHARED_MEMORY_FALLBACK_H_
#define SRC_TRACING_IPC_SHARED_MEMORY_FALLBACK_H_

#include <memory>

#include "perfetto/base/build_config.h"

#include "perfetto/base/build_config.h"
#include "perfetto/ext/base/paged_memory.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/tracing/core/shared_memory.h"

namespace perfetto {

// An implementation of the ShareMemory interface that allocates memory that can
// only be shared intra-process.
// template paramter |producer_only| denotes whether the memory is only visible
// to the producer (default false).
template <bool producer_only = false>
class InProcessSharedMemory : public SharedMemory {
 public:
  explicit InProcessSharedMemory(size_t size)
      : mem_(base::PagedMemory::Allocate(size)) {}
  ~InProcessSharedMemory() override = default;

  static std::unique_ptr<InProcessSharedMemory<producer_only>> Create(
      size_t size = GetDefaultSize()) {
    return std::make_unique<InProcessSharedMemory<producer_only>>(size);
  }

  // SharedMemory implementation.
  void* start() const override { return mem_.Get(); }
  size_t size() const override { return mem_.size(); }
  bool is_fallback() const override { return producer_only; }

  class Factory : public SharedMemory::Factory {
   public:
    ~Factory() override = default;
    std::unique_ptr<SharedMemory> CreateSharedMemory(size_t size) override {
      return InProcessSharedMemory<producer_only>::Create(size);
    }
  };

 private:
  static constexpr size_t GetDefaultSize() {
    return static_cast<size_t>(128 * 1024);
  }

  base::PagedMemory mem_;
};

// A fallback implementation of SharedMemory and its factory for producer
// endpoints that don't support shared memory (e.g. vsock).
using SharedMemoryFallback = InProcessSharedMemory</*producer_only=*/true>;

}  // namespace perfetto

#endif  // SRC_TRACING_IPC_SHARED_MEMORY_FALLBACK_H_
