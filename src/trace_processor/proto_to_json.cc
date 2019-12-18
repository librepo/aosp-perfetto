/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include <vector>

#include <google/protobuf/descriptor.h>
#include <google/protobuf/descriptor.pb.h>
#include <google/protobuf/dynamic_message.h>
#include <google/protobuf/message.h>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
#include "src/trace_processor/proto_to_json.h"

namespace perfetto {
namespace trace_processor {
namespace proto_to_json {

namespace {

std::string EscapeJsonString(const std::string& raw) {
  std::string ret;
  for (auto it = raw.cbegin(); it != raw.cend(); it++) {
    switch (*it) {
      case '\\':
        ret += "\\\\";
        break;
      case '"':
        ret += "\\\"";
        break;
      case '/':
        ret += "\\/";
        break;
      case '\b':
        ret += "\\b";
        break;
      case '\f':
        ret += "\\f";
        break;
      case '\n':
        ret += "\\n";
        break;
      case '\r':
        ret += "\\r";
        break;
      case '\t':
        ret += "\\t";
        break;
      default:
        ret += *it;
        break;
    }
  }
  return '"' + ret + '"';
}

std::string FieldToJson(const google::protobuf::Message& message,
                        const google::protobuf::FieldDescriptor* field_desc,
                        int idx,
                        uint32_t indent) {
  using google::protobuf::FieldDescriptor;

  const google::protobuf::Reflection* ref = message.GetReflection();
  bool is_repeated = field_desc->is_repeated();
  switch (field_desc->cpp_type()) {
    case FieldDescriptor::CppType::CPPTYPE_BOOL:
      return std::to_string(is_repeated
                                ? ref->GetRepeatedBool(message, field_desc, idx)
                                : ref->GetBool(message, field_desc));
    case FieldDescriptor::CppType::CPPTYPE_ENUM:
      return EscapeJsonString(
          is_repeated ? ref->GetRepeatedEnum(message, field_desc, idx)->name()
                      : ref->GetEnum(message, field_desc)->name());
    case FieldDescriptor::CppType::CPPTYPE_FLOAT:
      return std::to_string(
          is_repeated
              ? static_cast<double>(
                    ref->GetRepeatedFloat(message, field_desc, idx))
              : static_cast<double>(ref->GetFloat(message, field_desc)));
    case FieldDescriptor::CppType::CPPTYPE_INT32:
      return std::to_string(
          is_repeated ? ref->GetRepeatedInt32(message, field_desc, idx)
                      : ref->GetInt32(message, field_desc));
    case FieldDescriptor::CppType::CPPTYPE_INT64:
      return std::to_string(
          is_repeated ? ref->GetRepeatedInt64(message, field_desc, idx)
                      : ref->GetInt64(message, field_desc));
    case FieldDescriptor::CppType::CPPTYPE_DOUBLE:
      return std::to_string(
          is_repeated ? ref->GetRepeatedDouble(message, field_desc, idx)
                      : ref->GetDouble(message, field_desc));
    case FieldDescriptor::CppType::CPPTYPE_STRING:
      return EscapeJsonString(
          is_repeated ? ref->GetRepeatedString(message, field_desc, idx)
                      : ref->GetString(message, field_desc));
    case FieldDescriptor::CppType::CPPTYPE_UINT32:
      return std::to_string(
          is_repeated ? ref->GetRepeatedUInt32(message, field_desc, idx)
                      : ref->GetUInt32(message, field_desc));
    case FieldDescriptor::CppType::CPPTYPE_UINT64:
      return std::to_string(
          is_repeated ? ref->GetRepeatedInt64(message, field_desc, idx)
                      : ref->GetInt64(message, field_desc));
    case FieldDescriptor::CppType::CPPTYPE_MESSAGE:
      return MessageToJson(
          is_repeated ? ref->GetRepeatedMessage(message, field_desc, idx)
                      : ref->GetMessage(message, field_desc),
          indent);
  }
  PERFETTO_FATAL("For GCC");
}

std::string RepeatedFieldValuesToJson(
    const google::protobuf::Message& message,
    const google::protobuf::FieldDescriptor* field_desc,
    uint32_t indent) {
  const google::protobuf::Reflection* ref = message.GetReflection();
  std::string ret;
  for (int i = 0; i < ref->FieldSize(message, field_desc); ++i) {
    if (i != 0) {
      ret += ",";
    }
    ret += "\n" + std::string(indent, ' ') +
           FieldToJson(message, field_desc, i, indent);
  }
  return ret;
}

std::string MessageFieldsToJson(const google::protobuf::Message& message,
                                uint32_t indent) {
  const google::protobuf::Reflection* ref = message.GetReflection();
  std::vector<const google::protobuf::FieldDescriptor*> field_descs;
  ref->ListFields(message, &field_descs);

  std::string ret;
  uint32_t next_field_idx = 0;
  for (const google::protobuf::FieldDescriptor* field_desc : field_descs) {
    if (next_field_idx++ != 0) {
      ret += ",";
    }
    std::string value;
    if (field_desc->is_repeated()) {
      value = "[" + RepeatedFieldValuesToJson(message, field_desc, indent + 2) +
              "\n" + std::string(indent, ' ') + "]";
    } else {
      value = FieldToJson(message, field_desc, 0, indent);
    }
    const std::string& name = field_desc->is_extension()
                                  ? field_desc->full_name()
                                  : field_desc->name();
    ret += "\n" + std::string(indent, ' ') + "\"" + name + "\": " + value;
  }
  return ret;
}

/* message
   list fields.
   field descirptor = of the metric.
   get the descriptor of the field message type
   recurse.


   FooProto will become this ->
   blah.blah.foo_metric: {
     foo_field: "hello there",
     bar_field: {
       baz: 42,
     }
   }, __annotations: {
     "foo_field": {
       _options: null,
     },
     bar_field: {
       _type: "Bar",
       _options: "42",
     }
     "FooProto": {
        foo_field: {
          op: 34,
        }
       ebar_field: null,
     },
     "BarProto": {
       "baz": {
         opbaz: 42,
       }
     }
   }

   for each field
     print any options you would have.


   BarProto {
     int64 baz = 1 [opbaz = 42];
   }
   FooProto {
     string foo_field = 1 [op = 34];
     BarProto bar_field = 2;
   }

   for repeated values just add repeated: true somewhere.
*/

std::string MessageOptionsToJson(
    const google::protobuf::Message& message,
    // TODO: Get rid of one of these.
    const google::protobuf::Message* field_options_prototype,
    base::Optional<const google::protobuf::FieldDescriptor*> maybe_field_desc,
    uint32_t indent) {
  using google::protobuf::FieldDescriptor;
  std::string options_str;
  const google::protobuf::Reflection* message_ref = message.GetReflection();
  std::vector<const google::protobuf::FieldDescriptor*> subfield_descs;
  const google::protobuf::Message* msg_to_serialize = nullptr;

  uint32_t next_field_idx = 0;
  if (maybe_field_desc) {
    // Get the options for field desc.
    auto* field_desc = maybe_field_desc.value();
    const google::protobuf::FieldOptions& field_options = field_desc->options();
    if (field_options.ByteSizeLong() > 0) {
      google::protobuf::Message* options = field_options_prototype->New();
      options->ParseFromString(field_options.SerializeAsString());
      options_str =
          "\n" + std::string(indent + 2, ' ') +
          "\"__field_options\": " + MessageToJson(*options, indent + 2);
      next_field_idx += 1;
    }

    if (field_desc->cpp_type() == FieldDescriptor::CppType::CPPTYPE_MESSAGE) {
      const google::protobuf::Message* field_value =
          &(message_ref->GetMessage(message, field_desc));
      field_value->GetReflection()->ListFields(*field_value, &subfield_descs);
      msg_to_serialize = field_value;
    }
  } else {
    message_ref->ListFields(message, &subfield_descs);
    msg_to_serialize = &message;
  }

  std::string subfields_str;
  for (const google::protobuf::FieldDescriptor* sub_field_desc :
       subfield_descs) {
    if (next_field_idx++ != 0) {
      subfields_str += ",";  // TODO: This is not quite right. Need to also
                             // filter out subfields that has no options.
    }
    // TODO: Figure out what to do about repeated values.
    std::string subfield_options_str;
    if (sub_field_desc->is_repeated()) {
      subfield_options_str = "repeated-not-implemented";
    } else {
      subfield_options_str =
          MessageOptionsToJson(*msg_to_serialize, field_options_prototype,
                               sub_field_desc, indent + 2);
    }
    const std::string& name = sub_field_desc->is_extension()
                                  ? sub_field_desc->full_name()
                                  : sub_field_desc->name();

    subfields_str += "\n" + std::string(indent + 2, ' ') + "\"" + name +
                     "\": " + subfield_options_str;
  }

  return "{" + std::string(indent + 2, ' ') + options_str + subfields_str +
         "\n" + std::string(indent, ' ') + "}";
}

}  // namespace

// TODO: Passing the pool around will be inconvenient. Maybe we can make this a
// class?
std::string MessageToJson(const google::protobuf::Message& message,
                          uint32_t indent) {
  return "{" + MessageFieldsToJson(message, indent + 2) + '\n' +
         std::string(indent, ' ') + "}";
}

std::string MessageToJsonWithAnnotations(
    const google::protobuf::Message& message,
    const google::protobuf::Message* field_options_prototype,
    uint32_t indent) {
  std::string ret;

  ret = "{" + MessageFieldsToJson(message, indent + 2);
  ret += ",\n" + std::string(indent + 2, ' ') + "\"__annotations\": ";
  ret += MessageOptionsToJson(message, field_options_prototype, base::nullopt,
                              indent + 2);
  // ret += std::string(indent + 2, ' ') + "}";
  ret += '\n' + std::string(indent, ' ') + "}";
  return ret;
}

}  // namespace proto_to_json
}  // namespace trace_processor
}  // namespace perfetto
