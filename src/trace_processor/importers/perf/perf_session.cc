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

#include "src/trace_processor/importers/perf/perf_session.h"

#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/flat_set.h"
#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/trace_processor/ref_counted.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "protos/perfetto/trace/clock_snapshot.pbzero.h"
#include "src/trace_processor/importers/perf/id_index_record.h"
#include "src/trace_processor/importers/perf/perf_counter.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/importers/perf/perf_event_attr.h"
#include "src/trace_processor/importers/perf/perf_event_stream.h"
#include "src/trace_processor/importers/perf/reader.h"
#include "src/trace_processor/importers/perf/sample.h"
#include "src/trace_processor/storage/trace_storage.h"  // IWYU pragma: keep
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/build_id.h"

namespace perfetto::trace_processor::perf_importer {
namespace {
bool OffsetsMatch(const PerfEventAttr& attr, const PerfEventAttr& other) {
  return attr.id_offset_from_start() == other.id_offset_from_start() &&
         (!attr.sample_id_all() ||
          attr.id_offset_from_end() == other.id_offset_from_end());
}
}  // namespace

base::StatusOr<std::unique_ptr<PerfSession>> PerfSession::Builder::Build() {
  if (attr_with_ids_.empty()) {
    return base::ErrStatus("No perf_event_attr");
  }

  std::unique_ptr<PerfSession> session(new PerfSession(context_));

  std::vector<std::unique_ptr<PerfEventAttr>> attrs;
  base::FlatHashMap<uint64_t, PerfEventAttr*> attrs_by_id;
  for (const auto& entry : attr_with_ids_) {
    attrs.push_back(std::make_unique<PerfEventAttr>(
        context_, session->perf_session_id_, entry.attr));
    PerfEventAttr* attr = attrs.back().get();
    PerfEventAttr* first_attr = attrs.front().get();
    for (uint64_t id : entry.ids) {
      if (!OffsetsMatch(*first_attr, *attr)) {
        return base::ErrStatus("perf_event_attr with different id offsets");
      }

      if (!attrs_by_id.Insert(id, attr).second) {
        return base::ErrStatus(
            "Same id maps to multiple perf_event_attr: %" PRIu64, id);
      }
    }
  }
  PerfEventAttr* first_attr = attrs.front().get();
  if (attrs.size() > 1 && (!first_attr->id_offset_from_start().has_value() ||
                           (first_attr->sample_id_all() &&
                            !first_attr->id_offset_from_end().has_value()))) {
    return base::ErrStatus("No id offsets for multiple perf_event_attr");
  }
  session->attrs_ = std::move(attrs);
  session->attrs_by_id_ = std::move(attrs_by_id);
  return session;
}

PerfSession::PerfSession(TraceProcessorContext* context)
    : context_(context),
      perf_session_id_(context_->storage->mutable_linux_perf_session_table()
                           ->Insert({})
                           .id) {}

PerfSession::~PerfSession() = default;

base::StatusOr<const PerfEventAttr*> PerfSession::FindAttrForRecord(
    const perf_event_header& header,
    const TraceBlobView& payload) const {
  if (header.type >= PERF_RECORD_USER_TYPE_START) {
    return nullptr;
  }

  if (attrs_.size() == 1) {
    return attrs_.front().get();
  }

  if (header.type != PERF_RECORD_SAMPLE &&
      !attrs_.front().get()->sample_id_all()) {
    return attrs_.front().get();
  }

  uint64_t id;
  if (!ReadEventId(header, payload, id)) {
    return base::ErrStatus("Failed to read record id");
  }

  if (id == 0) {
    return attrs_.front().get();
  }

  auto it = attrs_by_id_.Find(id);
  if (!it) {
    return base::ErrStatus("No perf_event_attr for id %" PRIu64, id);
  }
  return *it;
}

base::StatusOr<PerfEventStream*> PerfSession::GetOrCreateStreamForEventId(
    uint64_t event_id) {
  auto it = streams_by_id_.Find(event_id);
  if (!it) {
    auto attr = attrs_by_id_.Find(event_id);
    if (!attr) {
      return base::ErrStatus("No perf_event_attr for id %" PRIu64, event_id);
    }
    it = streams_by_id_
             .Insert(event_id,
                     PerfEventStream::ForAttrWithId(context_, *attr, event_id))
             .first;
  }

  return it->get();
}

base::StatusOr<PerfEventStream*> PerfSession::GetStreamForSample(
    const Sample& sample) {
  if (!sample.id) {
    PERFETTO_CHECK(unique_stream_);
    return unique_stream_.get();
  }
  return GetOrCreateStreamForEventId(*sample.id);
}

bool PerfSession::SamplesHaveId() const {
  return attrs_.front()->id_offset_from_start().has_value();
}

bool PerfSession::ReadEventId(const perf_event_header& header,
                              const TraceBlobView& payload,
                              uint64_t& id) const {
  const PerfEventAttr& first = *attrs_.front();
  Reader reader(payload.copy());

  if (header.type != PERF_RECORD_SAMPLE) {
    PERFETTO_CHECK(first.id_offset_from_end().has_value());
    if (reader.size_left() < *first.id_offset_from_end()) {
      return false;
    }
    const size_t off = reader.size_left() - *first.id_offset_from_end();
    return reader.Skip(off) && reader.Read(id);
  }
  PERFETTO_CHECK(SamplesHaveId());
  return reader.Skip(*first.id_offset_from_start()) && reader.Read(id);
}

void PerfSession::SetEventName(uint64_t event_id, std::string name) {
  auto* it = attrs_by_id_.Find(event_id);
  if (!it) {
    return;
  }
  (*it)->SetEventName(std::move(name));
}

void PerfSession::SetEventName(uint32_t type,
                               uint64_t config,
                               const std::string& name) {
  for (auto& attr : attrs_) {
    if (attr->type() == type && attr->config() == config) {
      attr->SetEventName(name);
    }
  }
}

void PerfSession::AddBuildId(int32_t pid,
                             std::string filename,
                             BuildId build_id) {
  build_ids_.Insert({pid, std::move(filename)}, std::move(build_id));
}

std::optional<BuildId> PerfSession::LookupBuildId(
    uint32_t pid,
    const std::string& filename) const {
  // -1 is used in BUILD_ID feature to match any pid.
  static constexpr int32_t kAnyPid = -1;
  auto* it = build_ids_.Find({static_cast<int32_t>(pid), filename});
  if (!it) {
    it = build_ids_.Find({kAnyPid, filename});
  }
  return it ? std::make_optional(*it) : std::nullopt;
}

void PerfSession::SetCmdline(const std::vector<std::string>& args) {
  context_->storage->mutable_linux_perf_session_table()
      ->FindById(perf_session_id_)
      ->set_cmdline(context_->storage->InternString(
          base::StringView(base::Join(args, " "))));
}

base::FlatSet<ClockTracker::ClockId> PerfSession::GetAllClocks() const {
  base::FlatSet<ClockTracker::ClockId> res;
  for (const auto& attr : attrs_) {
    res.insert(attr->clock_id());
  }
  return res;
}

base::Status PerfSession::SetIdIndex(const std::vector<IdIndexEntry>& index) {
  if (streams_by_id_.size() != 0) {
    return base::ErrStatus("Streams already created");
  }

  if (!SamplesHaveId()) {
    return InitUniqueStream(index);
  }

  for (const auto& entry : index) {
    PerfEventAttr** attr = attrs_by_id_.Find(entry.id);
    if (!attr) {
      return base::ErrStatus("No attrs for id in id index: %" PRIu64, entry.id);
    }

    if (!streams_by_id_
             .Insert(entry.id,
                     PerfEventStream::ForIndexEntry(context_, *attr, entry))
             .second) {
      return base::ErrStatus("Duplicate id in id index: %" PRIu64, entry.id);
    }
  }

  return base::OkStatus();
}

base::Status PerfSession::InitUniqueStream(
    const std::vector<IdIndexEntry>& index) {
  PERFETTO_CHECK(!unique_stream_);

  if (index.size() != attrs_by_id_.size() || index.empty()) {
    return base::ErrStatus("Invalid id index");
  }

  if (index.size() == 1) {
    unique_stream_ = PerfEventStream::ForIndexEntry(
        context_, attrs_.front().get(), index.front());
    return base::OkStatus();
  }

  std::optional<uint64_t> unique_tid;
  for (const auto& entry : index) {
    if (entry.tid == std::numeric_limits<uint64_t>::max()) {
      return base::ErrStatus("Unique stream can only be per tid");
    }
    if (!unique_tid.has_value()) {
      unique_tid = entry.tid;
    }
    if (unique_tid != entry.tid) {
      return base::ErrStatus("Unique stream can only be per tid");
    }
  }

  // We are going to create a stream for all cpus
  unique_stream_ = PerfEventStream::ForTid(context_, attrs_.front().get(),
                                           static_cast<uint32_t>(*unique_tid));
  return base::OkStatus();
}

}  // namespace perfetto::trace_processor::perf_importer
