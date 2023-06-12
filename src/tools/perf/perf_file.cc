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

#include "src/tools/perf/perf_file.h"

#include <fcntl.h>
#include <linux/perf_event.h>
#include <sys/types.h>
#include <unistd.h>
#include <algorithm>
#include <cerrno>
#include <cinttypes>
#include <cstring>
#include <memory>
#include <optional>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/perf/perf.pb.h"
#include "src/tools/perf/perf_file_constants.h"
#include "src/tools/perf/perf_file_reader.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace tools {
namespace perf {
namespace {

class ProtoDump : public RecordVisitor {
 public:
  explicit ProtoDump(protos::PerfFile* file) : file_(*file) {
    PERFETTO_CHECK(file);
  }
  base::Status PerfSample(protos::PerfSample perf_sample) override {
    *file_.add_data_record()->mutable_perf_sample() = std::move(perf_sample);
    return base::OkStatus();
  }
  base::Status Mmap(protos::Mmap mmap) override {
    *file_.add_data_record()->mutable_mmap() = std::move(mmap);
    return base::OkStatus();
  }
  base::Status Mmap2(protos::Mmap2 mmap2) override {
    *file_.add_data_record()->mutable_mmap2() = std::move(mmap2);
    return base::OkStatus();
  }

 private:
  protos::PerfFile& file_;
};

base::Status ParsePerfSampleReadGroup(uint64_t read_format,
                                      uint64_t nr,
                                      RecordReader& reader,
                                      protos::PerfSample::Read& read) {
  if (read_format & PERF_FORMAT_ID) {
    struct Values {
      uint64_t value;
      uint64_t id;
    };
    std::vector<Values> values;
    values.resize(nr);
    RETURN_IF_ERROR(reader.ReadVector(values));

    auto* group = read.mutable_group_with_ids();
    for (const auto& v : values) {
      auto* value = group->add_value();
      value->set_value(v.value);
      value->set_id(v.id);
    }
    return base::OkStatus();
  }

  std::vector<uint64_t> values;
  values.resize(nr);
  RETURN_IF_ERROR(reader.ReadVector(values));
  auto* group = read.mutable_group();
  for (uint64_t value : values) {
    group->add_value(value);
  }

  return base::OkStatus();
}

base::Status ParsePerfSampleRead(uint64_t read_format,
                                 RecordReader& reader,
                                 protos::PerfSample::Read& read) {
  union {
    uint64_t nr;
    uint64_t value;
  } value_or_nr;

  RETURN_IF_ERROR(reader.ReadValue(value_or_nr));

  if (read_format & PERF_FORMAT_TOTAL_TIME_ENABLED) {
    uint64_t total_time_enabled;
    RETURN_IF_ERROR(reader.ReadValue(total_time_enabled));
    read.set_total_time_enabled(total_time_enabled);
  }

  if (read_format & PERF_FORMAT_TOTAL_TIME_RUNNING) {
    uint64_t total_time_running;
    RETURN_IF_ERROR(reader.ReadValue(total_time_running));
    read.set_total_time_running(total_time_running);
  }

  if (read_format & PERF_FORMAT_GROUP) {
    return ParsePerfSampleReadGroup(read_format, value_or_nr.nr, reader, read);
  }

  if (read_format & PERF_FORMAT_ID) {
    uint64_t id;
    RETURN_IF_ERROR(reader.ReadValue(id));
    read.set_id(id);
  }

  return base::OkStatus();
}

}  // namespace

RecordVisitor::~RecordVisitor() = default;

// static
base::StatusOr<std::unique_ptr<PerfFile>> PerfFile::Open(
    const std::string& filename) {
  base::ScopedFile fd(base::OpenFile(filename, O_RDONLY));
  if (!fd) {
    return base::ErrStatus("Failed to open file %s: %s", filename.c_str(),
                           strerror(errno));
  }

  auto reader = PerfFileReader::Create(std::move(fd));
  if (!reader.ok()) {
    return reader.status();
  }

  std::unique_ptr<PerfFile> file(new PerfFile(std::move(*reader)));
  RETURN_IF_ERROR(file->Init());

  return std::move(file);
}

PerfFile::PerfFile(PerfFileReader reader) : reader_(std::move(reader)) {}

PerfFile::~PerfFile() = default;

base::StatusOr<std::string> PerfFile::Dump() {
  protos::PerfFile file;
  ProtoDump dump(&file);
  reader_.FillProto(*file.mutable_file_header());
  attributes_.FillProto(file);
  features_.FillProto(*file.mutable_features());
  RETURN_IF_ERROR(ForEachRecord(dump));

  return file.SerializeAsString();
}

base::Status PerfFile::Init() {
  RETURN_IF_ERROR(attributes_.Parse(reader_));
  RETURN_IF_ERROR(features_.Parse(reader_));

  name_resolver_ = std::make_unique<PerfEventAttrNameResolver>(*this);
  return base::OkStatus();
}

base::Status PerfFile::ForEachRecord(RecordVisitor& visitor) {
  std::map<uint32_t, uint64_t> unknown_records;
  reader_.Seek(reader_.header().data_section);
  RecordReader record_reader(&reader_);
  while (record_reader.has_more_records()) {
    RETURN_IF_ERROR(record_reader.NextRecord());
    switch (record_reader.header().type) {
      case PERF_RECORD_SAMPLE: {
        protos::PerfSample perf_sample;
        RETURN_IF_ERROR(ParsePerfSample(record_reader, perf_sample));
        RETURN_IF_ERROR(visitor.PerfSample(std::move(perf_sample)));
        break;
      }

      case PERF_RECORD_MMAP: {
        protos::Mmap mmap;
        RETURN_IF_ERROR(ParseMmap(record_reader, mmap));
        RETURN_IF_ERROR(visitor.Mmap(std::move(mmap)));
        break;
      }

      case PERF_RECORD_MMAP2: {
        protos::Mmap2 mmap2;
        RETURN_IF_ERROR(ParseMmap2(record_reader, mmap2));
        RETURN_IF_ERROR(visitor.Mmap2(std::move(mmap2)));
        break;
      }

      default:
        ++unknown_records[record_reader.header().type];
        RETURN_IF_ERROR(record_reader.SkipToEndOfRecord());
        break;
    }
  }

  if (!unknown_records.empty()) {
    for (const auto& e : unknown_records)
      PERFETTO_ELOG("Found %" PRIu64 " records of unknown type %" PRIu32,
                    e.second, e.first);
  }

  return base::OkStatus();
}

base::Status PerfFile::ParsePerfSample(RecordReader& reader,
                                       protos::PerfSample& sample) const {
  uint64_t sample_type = attributes_.common_sample_type();
  std::optional<uint64_t> sample_id;
  const perf_event_attr* attr = nullptr;

  if (sample_type & PERF_SAMPLE_IDENTIFIER) {
    uint64_t tmp;
    RETURN_IF_ERROR(reader.ReadValue(tmp));
    sample.set_sample_id(tmp);
    sample_id = tmp;
    attr = attributes_.Find(*sample_id);
    if (!attr) {
      return base::ErrStatus("No attr for sample_id: %" PRIu64, *sample_id);
    }
    sample_type = attr->sample_type;
  }

  if (sample_type & PERF_SAMPLE_IP) {
    uint64_t ip;
    RETURN_IF_ERROR(reader.ReadValue(ip));
    sample.set_ip(ip);
  }

  if (sample_type & PERF_SAMPLE_TID) {
    struct {
      uint32_t pid;
      uint32_t tid;
    } tmp;
    RETURN_IF_ERROR(reader.ReadValue(tmp));
    sample.set_pid(tmp.pid);
    sample.set_tid(tmp.tid);
  }

  if (sample_type & PERF_SAMPLE_TIME) {
    uint64_t time;
    RETURN_IF_ERROR(reader.ReadValue(time));
    sample.set_time(time);
  }

  if (sample_type & PERF_SAMPLE_ADDR) {
    uint64_t addr;
    RETURN_IF_ERROR(reader.ReadValue(addr));
    sample.set_addr(addr);
  }

  if (sample_type & PERF_SAMPLE_ID) {
    uint64_t id;
    RETURN_IF_ERROR(reader.ReadValue(id));
    sample.set_id(id);
    if (!sample_id) {
      sample_id = id;
      attr = attributes_.Find(*sample_id);
      if (!attr) {
        return base::ErrStatus("No attr for sample_id: %" PRIu64, *sample_id);
      }
      sample_type = attr->sample_type;
    } else if (id != *sample_id) {
      return base::ErrStatus("Mismatching ids in sample. sample_id: %" PRIu64
                             ", id: %" PRIu64,
                             *sample_id, id);
    }
  }

  if (sample_type & PERF_SAMPLE_STREAM_ID) {
    uint64_t stream_id;
    RETURN_IF_ERROR(reader.ReadValue(stream_id));
    sample.set_stream_id(stream_id);
  }

  if (sample_type & PERF_SAMPLE_CPU) {
    struct {
      uint32_t cpu, res;
    } tmp;
    RETURN_IF_ERROR(reader.ReadValue(tmp));
    sample.set_cpu(tmp.cpu);
  }

  if (sample_type & PERF_SAMPLE_PERIOD) {
    uint64_t period;
    RETURN_IF_ERROR(reader.ReadValue(period));
    sample.set_period(period);
  }

  if (sample_type & PERF_SAMPLE_READ) {
    if (!sample_id || !attr) {
      return base::ErrStatus("PerfSample had no ID");
    }
    RETURN_IF_ERROR(
        ParsePerfSampleRead(attr->read_format, reader, *sample.mutable_read()));
  }

  if (sample_type & PERF_SAMPLE_CALLCHAIN) {
    uint64_t nr;
    RETURN_IF_ERROR(reader.ReadValue(nr));
    std::vector<uint64_t> ips;
    ips.resize(nr);
    RETURN_IF_ERROR(reader.ReadVector(ips));
    for (uint64_t ip : ips) {
      sample.add_ips(ip);
    }
  }

  if (sample_type & PERF_SAMPLE_RAW) {
    uint32_t size;
    RETURN_IF_ERROR(reader.ReadValue(size));
    std::vector<char> data;
    data.resize(size);
    RETURN_IF_ERROR(reader.ReadVector(data));
    sample.mutable_raw()->assign(data.data(), size);
  }

  return reader.SkipToEndOfRecord();
}

base::Status PerfFile::ParseMmap2(RecordReader& reader,
                                  protos::Mmap2& mmap) const {
  struct Data {
    uint32_t pid;
    uint32_t tid;
    uint64_t addr;
    uint64_t len;
    uint64_t pgoff;
    uint32_t maj;
    uint32_t min;
    uint64_t ino;
    uint64_t ino_generation;
    uint32_t prot;
    uint32_t flags;
    char filename;
  };

  if (reader.bytes_left() < sizeof(Data)) {
    return base::ErrStatus("Invalid size of MMAP2 record: %" PRIu64,
                           reader.bytes_left() + sizeof(perf_event_header));
  }

  std::vector<char> buffer;
  buffer.resize(reader.bytes_left());
  RETURN_IF_ERROR(reader.ReadVector(buffer));
  Data* data = reinterpret_cast<Data*>(buffer.data());
  if (buffer.back() != '\0') {
    return base::ErrStatus(
        "Invalid MMAP2 record: filename is not null terminated.");
  }

  mmap.set_pid(data->pid);
  mmap.set_tid(data->tid);
  mmap.set_addr(data->addr);
  mmap.set_len(data->len);
  mmap.set_pgoff(data->pgoff);
  mmap.set_maj(data->maj);
  mmap.set_min(data->min);
  mmap.set_ino(data->ino);
  mmap.set_ino_generation(data->ino_generation);
  mmap.set_prot(data->prot);
  mmap.set_flags(data->flags);
  mmap.set_filename(&data->filename);

  return base::OkStatus();
}

base::Status PerfFile::ParseMmap(RecordReader& reader,
                                 protos::Mmap& mmap) const {
  struct Data {
    uint32_t pid;
    uint32_t tid;
    uint64_t addr;
    uint64_t len;
    uint64_t pgoff;
    const char filename;
  };

  if (reader.bytes_left() < sizeof(Data)) {
    return base::ErrStatus("Invalid size of MMAP record: %" PRIu64,
                           reader.bytes_left() + sizeof(perf_event_header));
  }

  std::vector<char> buffer;
  buffer.resize(reader.bytes_left());
  RETURN_IF_ERROR(reader.ReadVector(buffer));
  Data* data = reinterpret_cast<Data*>(buffer.data());
  if (buffer.back() != '\0') {
    return base::ErrStatus(
        "Invalid MMAP record: filename is not null terminated.");
  }

  mmap.set_pid(data->pid);
  mmap.set_tid(data->tid);
  mmap.set_addr(data->addr);
  mmap.set_len(data->len);
  mmap.set_pgoff(data->pgoff);
  mmap.set_filename(&data->filename);

  return base::OkStatus();
}

std::optional<std::string> PerfFile::GetCounterName(
    const perf_event_attr* attr) const {
  return name_resolver_->FindName(attr);
}

PerfFile::PerfEventAttrNameResolver::PerfEventAttrNameResolver(
    const PerfFile& file) {
  for (const perf_event_attr* a : file.attributes().attrs()) {
    names_.emplace(a, std::nullopt);
  }

  if (file.features().has_event_descriptor()) {
    AddNamesFrom(file.features().event_descriptor());
  }

  if (file.features().has_simpleperf_meta_info()) {
    AddNamesFrom(file.features().simpleperf_meta_info());
  }
}

void PerfFile::PerfEventAttrNameResolver::AddNamesFrom(
    const protos::HeaderEventDescriptor& desc) {
  for (const auto& event : desc.event()) {
    auto it = std::find_if(
        names_.begin(), names_.end(),
        [&event](const std::pair<const perf_event_attr*,
                                 std::optional<std::string>>& entry) {
          return (!entry.second || entry.second->empty()) &&
                 entry.first->type ==
                     static_cast<uint32_t>(event.attr().type()) &&
                 entry.first->config == event.attr().config();
        });
    if (it == names_.end()) {
      continue;
    }
    it->second = event.event_string();
  }
}

void PerfFile::PerfEventAttrNameResolver::AddNamesFrom(
    const protos::SimpleperfMetaInfo& meta_info) {
  for (const auto& info : meta_info.event_type_info()) {
    auto it = std::find_if(
        names_.begin(), names_.end(),
        [&info](const std::pair<const perf_event_attr*,
                                std::optional<std::string>>& entry) {
          return (!entry.second || entry.second->empty()) &&
                 entry.first->type == info.type() &&
                 entry.first->config == info.config();
        });
    if (it == names_.end()) {
      continue;
    }
    it->second = info.name();
  }
}

std::optional<std::string> PerfFile::PerfEventAttrNameResolver::FindName(
    const perf_event_attr* attr) const {
  auto it = names_.find(attr);
  if (it == names_.end()) {
    return std::nullopt;
  }

  return it->second;
}

}  // namespace perf
}  // namespace tools
}  // namespace perfetto
