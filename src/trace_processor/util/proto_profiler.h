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

#ifndef SRC_TRACE_PROCESSOR_UTIL_PROTO_PROFILER_H_
#define SRC_TRACE_PROCESSOR_UTIL_PROTO_PROFILER_H_

#include <algorithm>
#include <vector>

#include <unordered_map>

#include "perfetto/protozero/field.h"
#include "src/trace_processor/util/descriptors.h"

namespace perfetto {
namespace trace_processor {
namespace util {

class SizeProfileComputer {
 public:
  struct Field {
    Field(uint32_t field_idx_in,
          const FieldDescriptor* field_descriptor_in,
          uint32_t type_in,
          const ProtoDescriptor* proto_descriptor_in)
        : field_idx(field_idx_in),
          field_descriptor(field_descriptor_in),
          type(type_in),
          proto_descriptor(proto_descriptor_in) {}

    uint32_t field_idx;
    const FieldDescriptor* field_descriptor;

    uint32_t type;
    const ProtoDescriptor* proto_descriptor;

    bool has_field_name() const {
      return field_descriptor || field_idx == static_cast<uint32_t>(-1);
    }

    std::string field_name() const {
      if (field_descriptor)
        return field_descriptor->name();
      return "#unknown";
    }

    std::string type_name() const {
      if (proto_descriptor)
        return proto_descriptor->full_name();
      return protos::pbzero::FieldDescriptorProto::Type_Name(
          static_cast<protos::pbzero::FieldDescriptorProto::Type>(type));
    }

    bool operator==(const Field& other) const {
      return field_idx == other.field_idx && type == other.type;
    }
  };
  using FieldPath = std::vector<Field>;

  explicit SizeProfileComputer(DescriptorPool* pool);

  // Returns a list of samples (i.e. all encountered field sizes) for each
  // field path in trace proto.
  // TODO(kraskevich): consider switching to internal DescriptorPool.

  void Init(const uint8_t* ptr, size_t size, const std::string& message_type);

  base::Optional<size_t> GetNext();
  const FieldPath& GetPath() const { return field_path_; }

  operator bool() const;

 private:
  size_t GetFieldSize(const protozero::Field& f);

  struct State {
    const ProtoDescriptor* descriptor;
    protozero::ProtoDecoder decoder;
    size_t overhead;
    size_t unknown;
  };

  DescriptorPool* pool_;
  // The current 'stack' we're considering as we parse the protobuf.
  // For example if we're currently looking at the varint field baz which is
  // nested inside message Bar which is in turn a field named bar on the message
  // Foo. Then the stack would be: Foo, #bar, Bar, #baz, int
  // We keep track of both the field names (#bar, #baz) and the field types
  // (Foo, Bar, int) as sometimes we are intrested in which fields are big
  // and sometimes which types are big.
  FieldPath field_path_;

  std::vector<State> state_stack_;
  bool should_pop_ = false;

  // Information about each field path seen.
  // PathToSamplesMap path_to_samples_;
};

}  // namespace util
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_UTIL_PROTO_PROFILER_H_
