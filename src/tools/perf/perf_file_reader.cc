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

#include "src/tools/perf/perf_file_reader.h"

#include <unistd.h>
#include <cinttypes>
#include <cstddef>
#include <limits>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "protos/perfetto/perf/perf.pb.h"
#include "src/tools/perf/perf_file_constants.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace tools {
namespace perf {
namespace {
base::StatusOr<uint64_t> GetFileSize(int fd) {
  off_t pos = lseek(fd, 0, SEEK_END);
  if (pos < 0) {
    return base::ErrStatus("lseek error: %s", strerror(errno));
  }
  pos = lseek(fd, 0, SEEK_CUR);
  if (pos < 0) {
    return base::ErrStatus("lseek error: %s", strerror(errno));
  }
  return static_cast<uint64_t>(pos);
}

base::Status SeekFd(int fd, uint64_t offset) {
  off_t pos = lseek(fd, static_cast<off_t>(offset), SEEK_SET);
  if (pos < 0) {
    return base::ErrStatus("lseek error: %s", strerror(errno));
  }
  if (offset != static_cast<uint64_t>(pos)) {
    return base::ErrStatus("lseek error: EOF");
  }
  return base::OkStatus();
}

std::vector<protos::FeatureId> GetFeatureIds(const bin::FileHeader& header) {
  std::vector<protos::FeatureId> feature_ids;
  uint8_t id = 0;
  static_assert(sizeof(header.features) * 8 - 1 <=
                std::numeric_limits<uint8_t>::max());
  for (uint64_t chunk : header.features) {
    for (size_t i = 0; i < sizeof(chunk) * 8; ++i) {
      if (chunk & 1) {
        feature_ids.push_back(bin::ToFeatureId(id));
      }
      chunk >>= 1;
      ++id;
    }
  }
  return feature_ids;
}

template <class T>
void ZeroInitialize(T& dest) {
  static_assert(std::has_unique_object_representations_v<T>);
  memset(&dest, 0, sizeof(T));
}

}  // namespace

GenericReader::~GenericReader() = default;

base::Status GenericReader::ReadPerfEventAttr(perf_event_attr& attr,
                                              size_t attr_size) {
  const size_t attr_bytes_to_read =
      std::min(attr_size, sizeof(perf_event_attr));
  const size_t attr_bytes_to_skip = attr_size - attr_bytes_to_read;

  ZeroInitialize(attr);
  RETURN_IF_ERROR(Read(&attr, attr_bytes_to_read));
  if (attr.size != attr_size) {
    return base::ErrStatus("Invalid attr size. Expected %" PRIu64
                           ", but found %" PRIu32,
                           attr_size, attr.size);
  }
  return (Ignore(attr_bytes_to_skip));
}

base::Status GenericReader::ReadPerfHeaderString(std::string& out) {
  uint32_t len;
  RETURN_IF_ERROR(ReadValue(len));
  if (len == 0) {
    return base::ErrStatus("Zero len in perf_header_string");
  }
  std::vector<char> buf;
  buf.resize(len);
  RETURN_IF_ERROR(ReadVector(buf));
  if (buf.back() != '\0') {
    return base::ErrStatus(
        "String in perf_header_string must be null terminated.");
  }

  out = buf.data();
  return base::OkStatus();
}

// static
base::StatusOr<PerfFileReader> PerfFileReader::Create(base::ScopedFile fd) {
  PerfFileReader reader(std::move(fd));
  RETURN_IF_ERROR(reader.Init());
  return std::move(reader);
}

base::Status PerfFileReader::Init() {
  base::StatusOr<uint64_t> file_size = GetFileSize(*fd_);
  if (!file_size.ok()) {
    return file_size.status();
  }
  file_size_ = *file_size;
  bytes_left_ = *file_size;
  RETURN_IF_ERROR(SeekFd(*fd_, 0));

  RETURN_IF_ERROR(ReadValue(header_));

  if (header_.header_size != sizeof(bin::FileHeader)) {
    return base::ErrStatus("Invalid header size: expected %" PRIu64
                           ", but found %" PRIu64,
                           sizeof(bin::FileHeader), header_.header_size);
  }
  RETURN_IF_ERROR(ValidateHeader(header_));

  return InitFeatureSections();
}

base::Status PerfFileReader::InitFeatureSections() {
  std::vector<protos::FeatureId> feature_ids = GetFeatureIds(header_);
  RETURN_IF_ERROR(Seek(bin::Section{
      header_.data_section.end(), feature_ids.size() * sizeof(bin::Section)}));

  for (protos::FeatureId id : feature_ids) {
    RETURN_IF_ERROR(ReadSection(feature_sections_[id]));
  }

  return base::OkStatus();
}

base::Status PerfFileReader::Seek(const bin::Section& section) {
  RETURN_IF_ERROR(ValidateSection(section));
  base::Status status = SeekFd(*fd_, section.offset);
  bytes_left_ = status.ok() ? section.size : 0;
  return status;
}

PerfFileReader::PerfFileReader(base::ScopedFile fd)
    : fd_(std::move(fd)), bytes_left_(std::numeric_limits<uint64_t>::max()) {}

base::Status PerfFileReader::Ignore(size_t num_bytes) {
  if (num_bytes == 0) {
    return base::OkStatus();
  }
  if (num_bytes > bytes_left_) {
    return base::ErrStatus("Skipping past section end");
  }
  off_t pos = lseek(*fd_, static_cast<off_t>(num_bytes), SEEK_CUR);
  if (pos < 0) {
    return base::ErrStatus("lseek error: %s", strerror(errno));
  }
  bytes_left_ -= num_bytes;
  return base::OkStatus();
}

base::Status PerfFileReader::Read(void* dest, size_t dest_size) {
  if (dest_size > bytes_left_) {
    return base::ErrStatus("Reading past section end");
  }
  ssize_t size = base::Read(*fd_, dest, dest_size);
  if (size < 0) {
    return base::ErrStatus("Read failed: %s", strerror(errno));
  }
  if (static_cast<size_t>(size) < dest_size) {
    return base::ErrStatus("Read failed: EOF");
  }
  bytes_left_ -= dest_size;
  return base::OkStatus();
}

base::Status PerfFileReader::ValidateHeader(
    const bin::FileHeader& header) const {
  // TODO: Check for endianess (big endian will have letters reversed);
  if (memcmp(&header.magic, bin::FileHeader::PERF_MAGIC,
             sizeof(header.magic)) != 0) {
    return base::ErrStatus("Invalid file. Magic header not found");
  }

  if (header.attr_size == 0) {
    return base::ErrStatus("Invalid attribute size %" PRIu64, header.attr_size);
  }

  if (header.attrs_section.size % header.attr_size != 0) {
    return base::ErrStatus("Invalid attrs section size %" PRIu64,
                           header.attrs_section.size);
  }

  RETURN_IF_ERROR(ValidateSection(header.attrs_section));
  RETURN_IF_ERROR(ValidateSection(header.data_section));
  RETURN_IF_ERROR(ValidateSection(header.event_types_section));

  return base::OkStatus();
}

base::Status PerfFileReader::ValidateSection(
    const bin::Section& section) const {
  if (section.offset != 0 && section.offset + section.size > file_size_) {
    return base::ErrStatus("Invalid section: offset: %" PRIu64
                           " size: %" PRIu64,
                           section.offset, section.size);
  }
  return base::OkStatus();
}

base::Status PerfFileReader::ReadSection(bin::Section& section) {
  bin::Section tmp;
  RETURN_IF_ERROR(ReadValue(tmp));
  RETURN_IF_ERROR(ValidateSection(tmp));
  section = std::move(tmp);
  return base::OkStatus();
}

void PerfFileReader::FillProto(protos::FileHeader& header) {
  header_.FillProto(header);
  for (const auto& entry : feature_sections_) {
    protos::FeatureHeader* f = header.add_feature_header();
    f->set_id(entry.first);
    entry.second.FillProto(*f->mutable_section());
  }
}

RecordReader::RecordReader(PerfFileReader* reader)
    : reader_(*reader), record_bytes_left_(0) {
  PERFETTO_CHECK(reader);
}

base::Status RecordReader::NextRecord() {
  if (record_bytes_left_ != 0) {
    return base::ErrStatus("Unread record data");
  }

  if (reader_.bytes_left() == 0) {
    return base::ErrStatus("No more records");
  }

  RETURN_IF_ERROR(reader_.ReadValue(record_header_));
  if (record_header_.size < sizeof(record_header_)) {
    return base::ErrStatus("Invalid record length %" PRIu16,
                           record_header_.size);
  }
  record_bytes_left_ = record_header_.size - sizeof(record_header_);
  if (record_bytes_left_ > reader_.bytes_left()) {
    return base::ErrStatus("Record goes beyond data section %" PRIu16,
                           record_header_.size);
  }
  return base::OkStatus();
}

base::Status RecordReader::Read(void* dest, size_t dest_size) {
  if (dest_size > record_bytes_left_) {
    return base::ErrStatus("Read past record");
  }
  record_bytes_left_ -= dest_size;
  return reader_.Read(dest, dest_size);
}

base::Status RecordReader::SkipToEndOfRecord() {
  RETURN_IF_ERROR(reader_.Ignore(record_bytes_left_));
  record_bytes_left_ = 0;
  return base::OkStatus();
}

base::Status RecordReader::Ignore(size_t num_bytes) {
  if (num_bytes > record_bytes_left_) {
    return base::ErrStatus("Ignore past record");
  }
  record_bytes_left_ -= num_bytes;
  return reader_.Ignore(num_bytes);
}

}  // namespace perf
}  // namespace tools
}  // namespace perfetto
