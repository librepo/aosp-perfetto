#include "src/trace_processor/util/protozero_to_text.h"

#include <sstream>

#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/ext/base/subprocess.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/proto_utils.h"
#include "protos/perfetto/common/descriptor.pbzero.h"
#include "src/trace_processor/util/descriptors.h"

// This is the highest level that this protozero to text supports.
#include "src/trace_processor/importers/track_event.descriptor.h"

namespace perfetto {
namespace trace_processor {
namespace protozero_to_text {

namespace {

using protozero::proto_utils::ProtoWireType;
using FieldDescriptorProto = protos::pbzero::FieldDescriptorProto;

// This function matches the implementation of TextFormatEscaper.escapeBytes
// from the Java protobuf library.
std::string QuoteAndEscapeTextProtoString(const std::string& raw) {
  std::string ret;
  for (auto it = raw.cbegin(); it != raw.cend(); it++) {
    switch (*it) {
      case '\a':
        ret += "\\a";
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
      case '\v':
        ret += "\\v";
        break;
      case '\\':
        ret += "\\\\";
        break;
      case '\'':
        ret += "\\\'";
        break;
      case '"':
        ret += "\\\"";
        break;
      default:
        // Only ASCII characters between 0x20 (space) and 0x7e (tilde) are
        // printable; other byte values are escaped with 3-character octal
        // codes.
        if (*it >= 0x20 && *it <= 0x7e) {
          ret += *it;
        } else {
          ret += '\\';

          // Cast to unsigned char to make the right shift unsigned as well.
          unsigned char c = static_cast<unsigned char>(*it);
          ret += ('0' + ((c >> 6) & 3));
          ret += ('0' + ((c >> 3) & 7));
          ret += ('0' + (c & 7));
        }
        break;
    }
  }
  return '"' + ret + '"';
}

// Append |to_add| which is something string like to |out|.
template <typename T>
void StrAppend(std::string* out, const T& to_add) {
  out->reserve(out->size() + base::StringView(to_add).size());
  out->append(to_add);
}

void IncreaseIndents(std::string* out) {
  StrAppend(out, "  ");
}

void DecreaseIndents(std::string* out) {
  PERFETTO_DCHECK(out->size() >= 2);
  out->erase(out->size() - 2);
}

std::string FormattedFieldDescriptorName(
    const FieldDescriptor& field_descriptor) {
  if (field_descriptor.is_extension()) {
    // Libprotobuf formatter always formats extension field names as fully
    // qualified names.
    // TODO(b/197625974): Assuming for now all our extensions will belong to the
    // perfetto.protos package. Update this if we ever want to support extendees
    // in different package.
    return "[perfetto.protos." + field_descriptor.name() + "]";
  } else {
    return field_descriptor.name();
  }
}

void PrintVarIntField(const FieldDescriptor* fd,
                      const protozero::Field& field,
                      const DescriptorPool& pool,
                      std::ostream* out) {
  uint32_t type = fd ? fd->type() : 0;
  switch (type) {
    case FieldDescriptorProto::TYPE_INT32:
      *out << fd->name() << ": " << std::to_string(field.as_int32());
      return;
    case FieldDescriptorProto::TYPE_SINT32:
      *out << fd->name() << ": " << std::to_string(field.as_sint32());
      return;
    case FieldDescriptorProto::TYPE_UINT32:
      *out << fd->name() << ": " << std::to_string(field.as_uint32());
      return;
    case FieldDescriptorProto::TYPE_INT64:
      *out << fd->name() << ": " << std::to_string(field.as_int64());
      return;
    case FieldDescriptorProto::TYPE_SINT64:
      *out << fd->name() << ": " << std::to_string(field.as_sint64());
      return;
    case FieldDescriptorProto::TYPE_UINT64:
      *out << fd->name() << ": " << std::to_string(field.as_uint64());
      return;
    case FieldDescriptorProto::TYPE_BOOL:
      *out << fd->name() << ": " << (field.as_bool() ? "true" : "false");
      return;
    case FieldDescriptorProto::TYPE_ENUM: {
      auto opt_enum_descriptor_idx =
          pool.FindDescriptorIdx(fd->resolved_type_name());
      if (!opt_enum_descriptor_idx)
        break;
      auto opt_enum_string =
          pool.descriptors()[*opt_enum_descriptor_idx].FindEnumString(
              field.as_int32());
      if (!opt_enum_string)
        break;
      *out << fd->name() << ": " << *opt_enum_string;
      return;
    }
    case 0:
    default:
      break;
  }
  *out << std::to_string(field.id()) << ": "
       << std::to_string(field.as_uint64());
}

void PrintFixed32Field(const FieldDescriptor* fd,
                       const protozero::Field& field,
                       std::ostream* out) {
  uint32_t type = fd ? fd->type() : 0;
  switch (type) {
    case FieldDescriptorProto::TYPE_SFIXED32:
      *out << fd->name() << ": " << std::to_string(field.as_int32());
      break;
    case FieldDescriptorProto::TYPE_FIXED32:
      *out << fd->name() << ": " << std::to_string(field.as_uint32());
      break;
    case FieldDescriptorProto::TYPE_FLOAT:
      *out << fd->name() << ": " << std::to_string(field.as_float());
      break;
    case 0:
    default:
      base::StackString<12> padded_hex("0x%08" PRIx32, field.as_uint32());
      *out << std::to_string(field.id()) << ": " << padded_hex.c_str();
      break;
  }
}

void PrintFixed64Field(const FieldDescriptor* fd,
                       const protozero::Field& field,
                       std::ostream* out) {
  uint32_t type = fd ? fd->type() : 0;
  switch (type) {
    case FieldDescriptorProto::TYPE_SFIXED64:
      *out << fd->name() << ": " << std::to_string(field.as_int64());
      break;
    case FieldDescriptorProto::TYPE_FIXED64:
      *out << fd->name() << ": " << std::to_string(field.as_uint64());
      break;
    case FieldDescriptorProto::TYPE_DOUBLE:
      *out << fd->name() << ": " << std::to_string(field.as_double());
      break;
    case 0:
    default:
      base::StackString<20> padded_hex("0x%016" PRIx64, field.as_uint64());
      *out << std::to_string(field.id()) << ": " << padded_hex.c_str();
      break;
  }
}

void ProtozeroToTextInternal(const std::string& type,
                             protozero::ConstBytes protobytes,
                             NewLinesMode new_lines_mode,
                             const DescriptorPool& pool,
                             std::string* indents,
                             std::ostream* output);

template <protozero::proto_utils::ProtoWireType wire_type, typename T>
void PrintPackedField(const FieldDescriptor& fd,
                      const protozero::Field& field,
                      NewLinesMode new_lines_mode,
                      const std::string& indents,
                      std::ostream* out) {
  const bool include_new_lines = new_lines_mode == kIncludeNewLines;
  bool err = false;
  bool first_output = true;
  for (protozero::PackedRepeatedFieldIterator<wire_type, T> it(
           field.data(), field.size(), &err);
       it; it++) {
    T value = *it;
    if (!first_output) {
      if (include_new_lines) {
        *out << "\n" << indents;
      } else {
        *out << " ";
      }
    }
    *out << fd.name() << ": " << std::to_string(value);
    first_output = false;
  }
  // If err is true, some data was corrupted. For wire_type == kVarInt, some
  // values might have been read anyway.
}

void PrintLengthDelimitedField(const FieldDescriptor* fd,
                               const protozero::Field& field,
                               NewLinesMode new_lines_mode,
                               std::string* indents,
                               const DescriptorPool& pool,
                               std::ostream* out) {
  const bool include_new_lines = new_lines_mode == kIncludeNewLines;
  uint32_t type = fd ? fd->type() : 0;
  switch (type) {
    case FieldDescriptorProto::TYPE_BYTES:
    case FieldDescriptorProto::TYPE_STRING: {
      std::string value = QuoteAndEscapeTextProtoString(field.as_std_string());
      *out << fd->name() << ": " << value;
      break;
    }
    case FieldDescriptorProto::TYPE_MESSAGE:
      *out << FormattedFieldDescriptorName(*fd) << " {";
      if (include_new_lines) {
        IncreaseIndents(indents);
      }
      ProtozeroToTextInternal(fd->resolved_type_name(), field.as_bytes(),
                              new_lines_mode, pool, indents, out);
      if (include_new_lines) {
        DecreaseIndents(indents);
        *out << "\n" << *indents << "}";
      } else {
        *out << " }";
      }
      break;
    case FieldDescriptorProto::TYPE_DOUBLE:
      PrintPackedField<protozero::proto_utils::ProtoWireType::kFixed64, double>(
          *fd, field, new_lines_mode, *indents, out);
      break;
    case FieldDescriptorProto::TYPE_FLOAT:
      PrintPackedField<protozero::proto_utils::ProtoWireType::kFixed32, float>(
          *fd, field, new_lines_mode, *indents, out);
      break;
    case FieldDescriptorProto::TYPE_INT64:
      PrintPackedField<protozero::proto_utils::ProtoWireType::kVarInt, int64_t>(
          *fd, field, new_lines_mode, *indents, out);
      break;
    case FieldDescriptorProto::TYPE_UINT64:
      PrintPackedField<protozero::proto_utils::ProtoWireType::kVarInt,
                       uint64_t>(*fd, field, new_lines_mode, *indents, out);
      break;
    case FieldDescriptorProto::TYPE_INT32:
      PrintPackedField<protozero::proto_utils::ProtoWireType::kVarInt, int32_t>(
          *fd, field, new_lines_mode, *indents, out);
      break;
    case FieldDescriptorProto::TYPE_FIXED64:
      PrintPackedField<protozero::proto_utils::ProtoWireType::kFixed64,
                       uint64_t>(*fd, field, new_lines_mode, *indents, out);
      break;
    case FieldDescriptorProto::TYPE_FIXED32:
      PrintPackedField<protozero::proto_utils::ProtoWireType::kFixed32,
                       uint32_t>(*fd, field, new_lines_mode, *indents, out);
      break;
    case FieldDescriptorProto::TYPE_UINT32:
      PrintPackedField<protozero::proto_utils::ProtoWireType::kVarInt,
                       uint32_t>(*fd, field, new_lines_mode, *indents, out);
      break;
    case FieldDescriptorProto::TYPE_SFIXED32:
      PrintPackedField<protozero::proto_utils::ProtoWireType::kFixed32,
                       int32_t>(*fd, field, new_lines_mode, *indents, out);
      break;
    case FieldDescriptorProto::TYPE_SFIXED64:
      PrintPackedField<protozero::proto_utils::ProtoWireType::kFixed64,
                       int64_t>(*fd, field, new_lines_mode, *indents, out);
      break;
    // Bool repeated fields generate invalid code in protozero.
    case FieldDescriptorProto::TYPE_BOOL:
    // Enum packed repeated fields are not supported by our protoc plugin.
    case FieldDescriptorProto::TYPE_ENUM:
    // Zig-zag packed repeated fields are not supported by our protoc plugin.
    case FieldDescriptorProto::TYPE_SINT32:
    case FieldDescriptorProto::TYPE_SINT64:
    case 0:
    default:
      std::string value = QuoteAndEscapeTextProtoString(field.as_std_string());
      *out << std::to_string(field.id()) << ": " << value;
      break;
  }
}

// Recursive case function, Will parse |protobytes| assuming it is a proto of
// |type| and will use |pool| to look up the |type|. All output will be placed
// in |output| and between fields |separator| will be placed. When called for
// |indents| will be increased by 2 spaces to improve readability.
void ProtozeroToTextInternal(const std::string& type,
                             protozero::ConstBytes protobytes,
                             NewLinesMode new_lines_mode,
                             const DescriptorPool& pool,
                             std::string* indents,
                             std::ostream* output) {
  auto opt_proto_descriptor_idx = pool.FindDescriptorIdx(type);
  PERFETTO_DCHECK(opt_proto_descriptor_idx);
  auto& proto_descriptor = pool.descriptors()[*opt_proto_descriptor_idx];
  const bool include_new_lines = new_lines_mode == kIncludeNewLines;
  bool first = true;

  protozero::ProtoDecoder decoder(protobytes.data, protobytes.size);
  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    if (first) {
      // XXX this used to put output->empty(), we need to adjust everything.
      if (include_new_lines) {
        *output << "\n";
      } else {
        *output << " ";
      }
      first = false;
    }
    *output << *indents;
    auto* opt_field_descriptor = proto_descriptor.FindFieldByTag(field.id());
    switch (field.type()) {
      case ProtoWireType::kVarInt:
        PrintVarIntField(opt_field_descriptor, field, pool, output);
        break;
      case ProtoWireType::kLengthDelimited:
        PrintLengthDelimitedField(opt_field_descriptor, field, new_lines_mode,
                                  indents, pool, output);
        break;
      case ProtoWireType::kFixed32:
        PrintFixed32Field(opt_field_descriptor, field, output);
        break;
      case ProtoWireType::kFixed64:
        PrintFixed64Field(opt_field_descriptor, field, output);
        break;
    }
  }
  PERFETTO_DCHECK(decoder.bytes_left() == 0);
}

}  // namespace

void ProtozeroToText(const DescriptorPool& pool,
                     const std::string& type,
                     protozero::ConstBytes protobytes,
                     std::ostream* ostream,
                     NewLinesMode new_lines_mode,
                     uint32_t initial_indent_depth) {
#if 0
  std::string indent = std::string(2 * initial_indent_depth, ' ');
  ProtozeroToTextInternal(type, protobytes, new_lines_mode, pool, &indent,
                          ostream);
#else
  std::string proto_type = type;
  if (!proto_type.empty() && proto_type[0] == '.') {
    proto_type = proto_type.substr(1);
  }
  base::Subprocess p({"protoc", std::string("--decode=") + proto_type,
                      "-I/usr/local/google/home/ddiproietto/perfetto",
                      "/usr/local/google/home/ddiproietto/perfetto/src/"
                      "protozero/test/example_proto/test_messages.proto"});
  p.args.input = protobytes.ToStdString();
  p.args.stdout_mode = base::Subprocess::OutputMode::kBuffer;
  p.args.stderr_mode = base::Subprocess::OutputMode::kDevNull;
  base::ignore_result(pool);
  base::ignore_result(new_lines_mode);
  base::ignore_result(initial_indent_depth);
  p.Call();
  std::string out = p.output();
  if (!out.empty() && out.back() == '\n') {
    out.resize(out.size() - 1);
  }
  return out;
#endif
}

std::string DebugTrackEventProtozeroToText(const std::string& type,
                                           protozero::ConstBytes protobytes) {
  DescriptorPool pool;
  auto status = pool.AddFromFileDescriptorSet(kTrackEventDescriptor.data(),
                                              kTrackEventDescriptor.size());
  std::stringstream ss;
  PERFETTO_DCHECK(status.ok());
  ProtozeroToText(pool, type, protobytes, &ss, kIncludeNewLines);
  return ss.str();
}

std::string ShortDebugTrackEventProtozeroToText(
    const std::string& type,
    protozero::ConstBytes protobytes) {
  DescriptorPool pool;
  auto status = pool.AddFromFileDescriptorSet(kTrackEventDescriptor.data(),
                                              kTrackEventDescriptor.size());
  std::stringstream ss;
  PERFETTO_DCHECK(status.ok());
  ProtozeroToText(pool, type, protobytes, &ss, kSkipNewLines);
  return ss.str();
}

std::string ProtozeroEnumToText(const std::string& type, int32_t enum_value) {
  DescriptorPool pool;
  auto status = pool.AddFromFileDescriptorSet(kTrackEventDescriptor.data(),
                                              kTrackEventDescriptor.size());
  PERFETTO_DCHECK(status.ok());
  auto opt_enum_descriptor_idx = pool.FindDescriptorIdx(type);
  if (!opt_enum_descriptor_idx) {
    // Fall back to the integer representation of the field.
    return std::to_string(enum_value);
  }
  auto opt_enum_string =
      pool.descriptors()[*opt_enum_descriptor_idx].FindEnumString(enum_value);
  if (!opt_enum_string) {
    // Fall back to the integer representation of the field.
    return std::to_string(enum_value);
  }
  return *opt_enum_string;
}

void ProtozeroToText(const DescriptorPool& pool,
                     const std::string& type,
                     const std::vector<uint8_t>& protobytes,
                     std::ostream* ostream,
                     NewLinesMode new_lines_mode) {
  ProtozeroToText(pool, type,
                  protozero::ConstBytes{protobytes.data(), protobytes.size()},
                  ostream, new_lines_mode);
}

}  // namespace protozero_to_text
}  // namespace trace_processor
}  // namespace perfetto
