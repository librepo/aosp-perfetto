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

#include "src/tools/perf/perf_file_constants.h"
#include "perfetto/base/status.h"
#include "protos/perfetto/perf/perf.pb.h"
#include "src/trace_processor/util/status_macros.h"

#include <google/protobuf/repeated_field.h>
#include <cinttypes>
#include <cstddef>
#include <limits>

namespace perfetto {
namespace tools {
namespace perf {
namespace bin {
namespace {

template <class Enum>
Enum GetEnumValue(int in, bool (*validate)(int), Enum unknown) {
  if (validate(in)) {
    return static_cast<Enum>(in);
  }
  return unknown;
}

template <class Enum>
Enum GetEnumValue(uint in, bool (*validate)(int), Enum unknown) {
  return GetEnumValue(static_cast<int>(in), validate, unknown);
}

template <class Enum>
void FillProtoBitField(uint64_t bit_field,
                       bool (*validate)(int),
                       Enum unknown,
                       google::protobuf::RepeatedField<int>& field) {
  int bit = 0;
  for (size_t i = 0; i < sizeof(bit_field) * 8; ++i) {
    if (bit_field & 1) {
      field.Add(GetEnumValue(bit, validate, unknown));
    }
    bit_field >>= 1;
    ++bit;
  }
}

}  // namespace

void FillProto(const perf_event_attr& attr, protos::PerfEventAttr& proto) {
  proto.set_type(GetEnumValue(attr.type, protos::PerfType_IsValid,
                              protos::PERF_TYPE_UNKNOWN));
  proto.set_size(attr.size);
  proto.set_config(attr.config);
  if (attr.freq) {
    proto.set_sample_freq(attr.sample_freq);
  } else {
    proto.set_sample_period(attr.sample_period);
  }
  FillProtoBitField(attr.sample_type, protos::PerfEventSampleFormat_IsValid,
                    protos::PERF_SAMPLE_UNKNOWN, *proto.mutable_sample_type());
  FillProtoBitField(attr.read_format, protos::PerfEventReadFormat_IsValid,
                    protos::PERF_FORMAT_UNKNOWN, *proto.mutable_read_format());
}

protos::FeatureId ToFeatureId(uint8_t id) {
  return GetEnumValue(id, protos::FeatureId_IsValid, protos::FEATURE_UNKNOWN);
}

void Section::FillProto(protos::Section& section) const {
  section.set_offset(offset);
  section.set_size(size);
}

void FileHeader::FillProto(protos::FileHeader& header) const {
  header.set_magic(std::string(magic, sizeof(magic)));
  header.set_header_size(header_size);
  header.set_attr_size(attr_size);
  auto* section = header.mutable_attrs_section();
  section->set_offset(attrs_section.offset);
  section->set_size(attrs_section.size);
  section = header.mutable_data_section();
  section->set_offset(data_section.offset);
  section->set_size(data_section.size);
  section = header.mutable_event_types_section();
  section->set_offset(event_types_section.offset);
  section->set_size(event_types_section.size);
}

}  // namespace bin
}  // namespace perf
}  // namespace tools
}  // namespace perfetto
