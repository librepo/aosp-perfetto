/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/util/track_event/track_event_args_parser.h"
#include "protos/perfetto/common/descriptor.pbzero.h"
#include "src/base/status_macros.h"
#include "src/util/track_event/descriptors.h"

#include "protos/perfetto/common/descriptor.pbzero.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/track_event/chrome_compositor_scheduler_state.pbzero.h"
#include "protos/perfetto/trace/track_event/source_location.pbzero.h"

namespace perfetto {
namespace util {

TrackEventArgsParser::Writer::~Writer() = default;

TrackEventArgsParser::ScopedStringAppender::ScopedStringAppender(
    const std::string& append,
    std::string* dest)
    : old_size_(dest->size()), str_(dest) {
  if (dest->empty()) {
    str_->reserve(append.size());
  } else {
    str_->reserve(old_size_ + 1 + append.size());
    str_->append(".");
  }
  str_->append(append);
}

TrackEventArgsParser::ScopedStringAppender::~ScopedStringAppender() {
  str_->erase(old_size_);
}

TrackEventArgsParser::TrackEventArgsParser(DescriptorPool& pool) : pool_(pool) {
  constexpr int kDefaultSize = 64;
  key_prefix_.key.reserve(kDefaultSize);
  key_prefix_.flat_key.reserve(kDefaultSize);
}

base::Status TrackEventArgsParser::ParseMessage(
    const protozero::ConstBytes& cb,
    const std::string& type,
    const std::vector<uint16_t>* fields,
    Writer& writer) {
  auto idx = pool_.FindDescriptorIdx(type);
  if (!idx) {
    return base::Status("Failed to find proto descriptor");
  }

  auto& descriptor = pool_.descriptors()[*idx];

  std::unordered_map<size_t, int> repeated_field_index;

  protozero::ProtoDecoder decoder(cb);
  for (protozero::Field f = decoder.ReadField(); f.valid();
       f = decoder.ReadField()) {
    auto field = descriptor.FindFieldByTag(f.id());
    if (!field) {
      // Unknown field, possibly an unknown extension.
      continue;
    }

    // If allowlist is not provided, reflect all fields. Otherwise, check if the
    // current field either an extension or is in allowlist.
    bool is_allowed =
        field->is_extension() || !fields ||
        std::find(fields->begin(), fields->end(), f.id()) != fields->end();

    if (!is_allowed) {
      // Field is neither an extension, nor is allowed to be
      // reflected.
      continue;
    }
    RETURN_IF_ERROR(
        ParseField(*field, repeated_field_index[f.id()], f, writer));
    if (field->is_repeated()) {
      repeated_field_index[f.id()]++;
    }
  }

  return base::OkStatus();
}

base::Status TrackEventArgsParser::ParseField(
    const FieldDescriptor& field_descriptor,
    int repeated_field_number,
    protozero::Field field,
    Writer& writer) {
  std::string prefix_part = field_descriptor.name();
  if (field_descriptor.is_repeated()) {
    std::string number = std::to_string(repeated_field_number);
    prefix_part.reserve(prefix_part.length() + number.length() + 2);
    prefix_part.append("[");
    prefix_part.append(number);
    prefix_part.append("]");
  }

  // In the args table we build up message1.message2.field1 as the column
  // name. This will append the ".field1" suffix to |key_prefix| and then
  // remove it when it goes out of scope.
  ScopedStringAppender scoped_prefix(prefix_part, &key_prefix_.key);
  ScopedStringAppender scoped_flat_key_prefix(field_descriptor.name(),
                                              &key_prefix_.flat_key);

  // If we have an override parser then use that instead and move onto the
  // next loop.
  if (base::Optional<base::Status> status = MaybeApplyOverride(field, writer)) {
    return *status;
  }

  // If this is not a message we can just immediately add the column name and
  // get the value out of |field|. However if it is a message we need to
  // recurse into it.
  if (field_descriptor.type() ==
      protos::pbzero::FieldDescriptorProto::TYPE_MESSAGE) {
    return ParseMessage(field.as_bytes(), field_descriptor.resolved_type_name(),
                        nullptr, writer);
  }

  WriteField(field_descriptor, field, writer);
  return base::OkStatus();
}

void TrackEventArgsParser::AddParsingOverride(std::string field,
                                              ParsingOverride func) {
  overrides_[std::move(field)] = std::move(func);
}

base::Optional<base::Status> TrackEventArgsParser::MaybeApplyOverride(
    const protozero::Field& field,
    Writer& writer) {
  auto it = overrides_.find(key_prefix_.flat_key);
  if (it == overrides_.end())
    return base::nullopt;
  return it->second(field, writer);
}

void TrackEventArgsParser::WriteField(const FieldDescriptor& descriptor,
                                      const protozero::Field& field,
                                      Writer& writer) {
  using FieldDescriptorProto = protos::pbzero::FieldDescriptorProto;
  switch (descriptor.type()) {
    case FieldDescriptorProto::TYPE_INT32:
    case FieldDescriptorProto::TYPE_SFIXED32:
    case FieldDescriptorProto::TYPE_FIXED32:
      writer.AddInteger(key_prefix_, field.as_int32());
      return;
    case FieldDescriptorProto::TYPE_SINT32:
      writer.AddInteger(key_prefix_, field.as_sint32());
      return;
    case FieldDescriptorProto::TYPE_INT64:
    case FieldDescriptorProto::TYPE_SFIXED64:
    case FieldDescriptorProto::TYPE_FIXED64:
      writer.AddInteger(key_prefix_, field.as_int64());
      return;
    case FieldDescriptorProto::TYPE_SINT64:
      writer.AddInteger(key_prefix_, field.as_sint64());
      return;
    case FieldDescriptorProto::TYPE_UINT32:
      writer.AddInteger(key_prefix_, field.as_uint32());
      return;
    case FieldDescriptorProto::TYPE_UINT64:
      writer.AddUnsignedInteger(key_prefix_, field.as_uint64());
      return;
    case FieldDescriptorProto::TYPE_BOOL:
      writer.AddBoolean(key_prefix_, field.as_bool());
      return;
    case FieldDescriptorProto::TYPE_DOUBLE:
      writer.AddDouble(key_prefix_, field.as_double());
      return;
    case FieldDescriptorProto::TYPE_FLOAT:
      writer.AddDouble(key_prefix_, static_cast<double>(field.as_float()));
      return;
    case FieldDescriptorProto::TYPE_STRING:
      writer.AddString(key_prefix_, field.as_string().ToStdString());
      return;
    case FieldDescriptorProto::TYPE_ENUM: {
      auto opt_enum_descriptor_idx =
          pool_.FindDescriptorIdx(descriptor.resolved_type_name());
      if (!opt_enum_descriptor_idx) {
        writer.AddInteger(key_prefix_, field.as_int32());
        return;
      }
      auto opt_enum_string =
          pool_.descriptors()[*opt_enum_descriptor_idx].FindEnumString(
              field.as_int32());
      if (!opt_enum_string) {
        // Fall back to the integer representation of the field.
        writer.AddInteger(key_prefix_, field.as_int32());
        return;
      }
      writer.AddString(key_prefix_, *opt_enum_string);
      return;
    }
    default: {
      PERFETTO_FATAL(
          "Tried to write value of type field %s (in proto type "
          "%s) which has type enum %d",
          descriptor.name().c_str(), descriptor.resolved_type_name().c_str(),
          descriptor.type());
    }
  }
}

}  // namespace util
}  // namespace perfetto
