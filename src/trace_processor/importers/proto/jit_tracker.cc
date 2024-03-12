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

#include "src/trace_processor/importers/proto/jit_tracker.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/base64.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/address_range.h"
#include "src/trace_processor/importers/common/mapping_tracker.h"
#include "src/trace_processor/importers/common/stack_profile_tracker.h"
#include "src/trace_processor/storage/stats.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/jit_tables_py.h"
#include "src/trace_processor/tables/metadata_tables_py.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {
namespace {

struct FrameKey {
  tables::StackProfileMappingTable::Id mapping_id;
  uint64_t rel_pc;
  struct Hasher {
    size_t operator()(const FrameKey& k) const {
      return static_cast<size_t>(
          base::Hasher::Combine(k.mapping_id.value, k.rel_pc));
    }
  };
  bool operator==(const FrameKey& other) const {
    return mapping_id == other.mapping_id && rel_pc == other.rel_pc;
  }
};

class JittedFunction {
 public:
  JittedFunction(tables::JitCodeTable::Id jit_code_id,
                 std::optional<uint32_t> symbol_set_id)
      : jit_code_id_(jit_code_id), symbol_set_id_(symbol_set_id) {}

  tables::JitCodeTable::Id jit_code_id() const { return jit_code_id_; }

  std::pair<FrameId, bool> InternFrame(TraceProcessorContext* context,
                                       FrameKey frame_key) {
    if (FrameId* id = interned_frames_.Find(frame_key); id) {
      return {*id, false};
    }

    FrameId frame_id =
        context->storage->mutable_stack_profile_frame_table()
            ->Insert({context->storage->jit_code_table()
                          .FindById(jit_code_id_)
                          ->function_name(),
                      frame_key.mapping_id,
                      static_cast<int64_t>(frame_key.rel_pc), symbol_set_id_})
            .id;
    interned_frames_.Insert(frame_key, frame_id);
    context->stack_profile_tracker->OnFrameCreated(frame_id);

    context->storage->mutable_jit_frame_table()->Insert(
        {jit_code_id_, frame_id});

    return {frame_id, true};
  }

 private:
  const tables::JitCodeTable::Id jit_code_id_;
  const std::optional<uint32_t> symbol_set_id_;
  base::FlatHashMap<FrameKey, FrameId, FrameKey::Hasher> interned_frames_;
};

class JitCacheImpl : public JitCache, public JitDelegate {
 public:
  JitCacheImpl(TraceProcessorContext* context,
               std::string name,
               UniquePid upid,
               AddressRange range)
      : context_(context), name_(std::move(name)), upid_(upid), range_(range) {}
  ~JitCacheImpl() override = default;

  // StackProfileTracker::JitDelegate

  tables::JitCodeTable::Id LoadCode(
      int64_t timestamp,
      UniqueTid utid,
      AddressRange code_range,
      StringId function_name,
      std::optional<SourceLocation> source_location,
      TraceBlobView native_code) override {
    PERFETTO_CHECK(range_.Contains(code_range));
    PERFETTO_CHECK(context_->storage->thread_table()
                       .FindById(tables::ThreadTable::Id(utid))
                       ->upid() == upid_);

    PERFETTO_CHECK(native_code.size() == 0 ||
                   native_code.size() == code_range.size());

    std::optional<uint32_t> symbol_set_id;
    if (source_location.has_value()) {
      // TODO(carlscab): Remove duplication via new SymbolTracker class
      symbol_set_id = context_->storage->symbol_table().row_count();
      context_->storage->mutable_symbol_table()->Insert(
          {*symbol_set_id, function_name, source_location->file_name,
           source_location->line_number});
    }

    auto* jit_code_table = context_->storage->mutable_jit_code_table();
    const auto jit_code_id =
        jit_code_table
            ->Insert({timestamp, std::nullopt, utid,
                      static_cast<int64_t>(code_range.start()),
                      static_cast<int64_t>(code_range.size()), function_name,
                      Base64Encode(native_code)})
            .id;

    functions_.DeleteOverlapsAndEmplace(
        [&](std::pair<const AddressRange, JittedFunction>& entry) {
          jit_code_table->FindById(entry.second.jit_code_id())
              ->set_estimated_delete_ts(timestamp);
        },
        code_range, jit_code_id, symbol_set_id);

    return jit_code_id;
  }

  // JitCache

  std::pair<FrameId, bool> InternFrame(
      VirtualMemoryMapping* mapping,
      uint64_t rel_pc,
      base::StringView function_name) override {
    FrameKey key{mapping->mapping_id(), rel_pc};

    if (auto it = functions_.Find(mapping->ToAddress(rel_pc));
        it != functions_.end()) {
      return it->second.InternFrame(context_, key);
    }

    if (FrameId* id = unknown_frames_.Find(key); id) {
      return {*id, false};
    }

    context_->storage->IncrementStats(stats::jit_unknown_frame);

    FrameId id =
        context_->storage->mutable_stack_profile_frame_table()
            ->Insert(
                {context_->storage->InternString(
                     function_name.empty()
                         ? base::StringView(
                               "[+" + base::Uint64ToHexString(rel_pc) + "]")
                         : function_name),
                 key.mapping_id, static_cast<int64_t>(rel_pc)})
            .id;
    unknown_frames_.Insert(key, id);
    return {id, true};
  }

  UserMemoryMapping& CreateMapping() override {
    CreateMappingParams params;
    params.memory_range = range_;
    params.name = "[jit: " + name_ + "]";
    return context_->mapping_tracker->CreateUserMemoryMapping(
        upid_, std::move(params));
  }

 private:
  StringId Base64Encode(const TraceBlobView& data) {
    return context_->storage->InternString(
        base::StringView(base::Base64Encode(data.data(), data.size())));
  }

  TraceProcessorContext* const context_;
  const std::string name_;
  const UniquePid upid_;
  const AddressRange range_;
  AddressRangeMap<JittedFunction> functions_;
  base::FlatHashMap<FrameKey, FrameId, FrameKey::Hasher> unknown_frames_;
};
}  // namespace

JitCache::~JitCache() = default;

JitTracker::~JitTracker() = default;

JitCache* JitTracker::CreateJitCache(std::string name,
                                     UniquePid upid,
                                     AddressRange range) {
  auto cache =
      std::make_unique<JitCacheImpl>(context_, std::move(name), upid, range);
  JitCache* cache_ptr = cache.get();
  JitDelegate* delegate = cache.get();
  // Dealing with overlaps is complicated. Do we delete the entire range, only
  // the overlap, how do we deal with requests to the old JitCache. And it
  // doesn't really happen in practice (e.g. for v8 you would need to delete an
  // isolate and recreate it.), so just make sure our assumption (this never
  // happens) is correct with a check.
  PERFETTO_CHECK(caches_[upid].Emplace(range, std::move(cache)));
  context_->mapping_tracker->AddJitRange(upid, range, delegate);
  return cache_ptr;
}

}  // namespace trace_processor
}  // namespace perfetto
