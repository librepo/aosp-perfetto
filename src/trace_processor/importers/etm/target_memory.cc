/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include "src/trace_processor/importers/etm/target_memory.h"

#include <memory>
#include <optional>

#include "perfetto/base/logging.h"
#include "perfetto/public/compiler.h"
#include "src/trace_processor/importers/common/address_range.h"
#include "src/trace_processor/importers/etm/virtual_address_space.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto::trace_processor::etm {

// static
void TargetMemory::InitStorage(TraceProcessorContext* context) {
  PERFETTO_CHECK(context->storage->etm_target_memory() == nullptr);
  context->storage->set_etm_target_memory(
      std::unique_ptr<Destructible>(new TargetMemory(context)));
}

TargetMemory::TargetMemory(TraceProcessorContext* context)
    : storage_(context->storage.get()) {
  const auto& mmap_table = storage_->mmap_record_table();
  Query q;
  q.order_type = Query::OrderType::kDistinct;
  q.orders = {mmap_table.upid().ascending()};

  auto it = mmap_table.FilterToIterator(q);
  while (it) {
    std::optional<UniquePid> upid = it.upid();
    if (upid) {
      user_memory_.Insert(
          *it.upid(), std::make_unique<VirtualAddressSpace>(storage_, upid));
    }
    for (++it; it && it.upid() == upid; ++it) {
    }
  }

  kernel_memory_ =
      std::make_unique<VirtualAddressSpace>(storage_, std::nullopt);
}
TargetMemory::~TargetMemory() = default;

VirtualAddressSpace* TargetMemory::FindUserSpaceForTid(uint32_t tid) const {
  if (auto user_mem = tid_to_space_.Find(tid); PERFETTO_LIKELY(user_mem)) {
    return *user_mem;
  }

  std::optional<UniquePid> upid = FindUpidForTid(tid);
  VirtualAddressSpace* vas = nullptr;
  if (upid) {
    auto it = user_memory_.Find(*upid);
    if (it) {
      vas = it->get();
    }
  }
  tid_to_space_.Insert(tid, vas);
  return vas;
}

std::optional<UniquePid> TargetMemory::FindUpidForTid(uint32_t tid) const {
  const auto& tread_table = storage_->thread_table();
  Query q;
  q.constraints = {tread_table.tid().eq(tid)};
  auto it = tread_table.FilterToIterator(q);
  if (!it) {
    return std::nullopt;
  }
  return it.upid();
}

const MappingVersion* TargetMemory::FindMapping(int64_t ts,
                                                uint32_t tid,
                                                uint64_t address) const {
  if (IsKernelAddress(address)) {
    return kernel_memory_->FindMapping(ts, address);
  }
  auto* vas = FindUserSpaceForTid(tid);
  if (!vas) {
    return nullptr;
  }
  return vas->FindMapping(ts, address);
}

const MappingVersion* TargetMemory::FindMapping(
    int64_t ts,
    uint32_t tid,
    const AddressRange& range) const {
  const MappingVersion* m = FindMapping(ts, tid, range.start());
  if (!m || range.end() > m->end()) {
    return nullptr;
  }
  return m;
}

}  // namespace perfetto::trace_processor::etm
