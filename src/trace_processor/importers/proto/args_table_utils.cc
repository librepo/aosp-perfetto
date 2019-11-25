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

#include "src/trace_processor/importers/proto/args_table_utils.h"

#include "protos/perfetto/common/descriptor.pbzero.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/track_event/chrome_compositor_scheduler_state.pbzero.h"
#include "protos/perfetto/trace/track_event/source_location.pbzero.h"

namespace perfetto {
namespace trace_processor {

namespace {

void AddStringToArgsTable(const std::string& field,
                          const protozero::ConstChars& str,
                          ProtoToArgsTable* const pb_to_args,
                          RowId row,
                          std::string* args_key) {
  ProtoToArgsTable::ScopedStringAppender scoped(field, args_key);
  auto val =
      pb_to_args->context()->storage->InternString(base::StringView(str));
  auto key =
      pb_to_args->context()->storage->InternString(base::StringView(*args_key));
  pb_to_args->context()->args_tracker->AddArg(row, key, key,
                                              Variadic::String(val));
}

std::string ChromeCompositorActionToString(
    protos::pbzero::ChromeCompositorSchedulerAction action) {
  using Action = protos::pbzero::ChromeCompositorSchedulerAction;
  switch (action) {
    case Action::CC_SCHEDULER_ACTION_NONE:
      return "NONE";
    case Action::CC_SCHEDULER_ACTION_SEND_BEGIN_MAIN_FRAME:
      return "SEND_BEGIN_MAIN_FRAME";
    case Action::CC_SCHEDULER_ACTION_COMMIT:
      return "COMMIT";
    case Action::CC_SCHEDULER_ACTION_ACTIVATE_SYNC_TREE:
      return "ACTIVATE_SYNC_TREE";
    case Action::CC_SCHEDULER_ACTION_DRAW_IF_POSSIBLE:
      return "DRAW_IF_POSSIBLE";
    case Action::CC_SCHEDULER_ACTION_DRAW_FORCED:
      return "DRAW_FORCED";
    case Action::CC_SCHEDULER_ACTION_DRAW_ABORT:
      return "DRAW_ABORT";
    case Action::CC_SCHEDULER_ACTION_BEGIN_LAYER_TREE_FRAME_SINK_CREATION:
      return "BEGIN_LAYER_TREE_FRAME_SINK_CREATION";
    case Action::CC_SCHEDULER_ACTION_PREPARE_TILES:
      return "PREPARE_TILES";
    case Action::CC_SCHEDULER_ACTION_INVALIDATE_LAYER_TREE_FRAME_SINK:
      return "INVALIDATE_LAYER_TREE_FRAME_SINK";
    case Action::CC_SCHEDULER_ACTION_PERFORM_IMPL_SIDE_INVALIDATION:
      return "PERFORM_IMPL_SIDE_INVALIDATION";
    case Action::CC_SCHEDULER_ACTION_NOTIFY_BEGIN_MAIN_FRAME_NOT_EXPECTED_UNTIL:
      return "NOTIFY_BEGIN_MAIN_FRAME_NOT_EXPECTED_UNTIL";
    case Action::CC_SCHEDULER_ACTION_NOTIFY_BEGIN_MAIN_FRAME_NOT_EXPECTED_SOON:
      return "NOTIFY_BEGIN_MAIN_FRAME_NOT_EXPECTED_SOON";
  }
  return "UnknownChromeCompositorSchedulerAction";
}

std::string ChromeCompositorDeadlineModeToString(
    protos::pbzero::ChromeCompositorSchedulerState::BeginImplFrameDeadlineMode
        mode) {
  using State = protos::pbzero::ChromeCompositorSchedulerState;
  switch (mode) {
    case State::DEADLINE_MODE_NONE:
      return "NONE";
    case State::DEADLINE_MODE_IMMEDIATE:
      return "IMMEDIATE";
    case State::DEADLINE_MODE_REGULAR:
      return "REGULAR";
    case State::DEADLINE_MODE_LATE:
      return "LATE";
    case State::DEADLINE_MODE_BLOCKED:
      return "BLOCKED";
  }
  return "UnknownBeginImplFrameDeadlineMode";
}
}  // namespace

ProtoToArgsTable::ScopedStringAppender::ScopedStringAppender(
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

ProtoToArgsTable::ScopedStringAppender::~ScopedStringAppender() {
  str_->erase(old_size_);
}

ProtoToArgsTable::ProtoToArgsTable(PacketSequenceState* sequence_state,
                                   size_t sequence_state_generation,
                                   TraceProcessorContext* context,
                                   std::string starting_prefix,
                                   size_t prefix_size_hint)
    : sequence_(std::make_pair(sequence_state, sequence_state_generation)),
      context_(context),
      prefix_(std::move(starting_prefix)) {
  prefix_.reserve(prefix_size_hint);
}

util::Status ProtoToArgsTable::AddProtoFileDescriptor(
    const uint8_t* proto_descriptor_array,
    size_t proto_descriptor_array_size) {
  return pool_.AddFromFileDescriptorSet(proto_descriptor_array,
                                        proto_descriptor_array_size);
}

util::Status ProtoToArgsTable::PutProtoIntoArgsTable(
    const protozero::ConstBytes& cb,
    const std::string& type,
    const std::unordered_map<std::string, ParsingOverride>&
        field_name_to_parsing_overrides,
    RowId row) {
  return PutProtoIntoArgsTableInternal(
      cb, type, field_name_to_parsing_overrides, row, &prefix_);
}

util::Status ProtoToArgsTable::PutProtoIntoArgsTableInternal(
    const protozero::ConstBytes& cb,
    const std::string& type,
    const std::unordered_map<std::string, ParsingOverride>&
        field_name_to_parsing_overrides,
    RowId row,
    std::string* prefix) {
  // Given |type| field the proto descriptor for this proto message.
  auto maybe_proto_descriptor_idx = pool_.FindDescriptorIdx(type);
  if (!maybe_proto_descriptor_idx) {
    return util::Status("Failed to find proto descriptor");
  }
  auto proto_descriptor = pool_.descriptors()[*maybe_proto_descriptor_idx];

  // Parse this message field by field until there are no bytes left.
  protozero::ProtoDecoder decoder(cb.data, cb.size);
  for (auto field = decoder.ReadField();
       decoder.bytes_left() > 0 || field.valid(); field = decoder.ReadField()) {
    if (!field.valid()) {
      return util::Status("Invalid field");
    }
    // Every field should be valid since this is compiled in. Find the
    // FieldDescriptor from the ProtoDescriptor.
    auto maybe_field_descriptor_idx = proto_descriptor.FindFieldIdx(field.id());
    if (!maybe_field_descriptor_idx) {
      return util::Status("Failed to find field descriptor");
    }
    const auto& field_descriptor =
        proto_descriptor.fields()[*maybe_field_descriptor_idx];

    // If we have an override parser then use that instead and move onto the
    // next loop.
    auto it = field_name_to_parsing_overrides.find(field_descriptor.name());
    if (it != field_name_to_parsing_overrides.end()) {
      if (it->second(proto_descriptor, field, this, row, prefix)) {
        continue;
      }
    }

    // In the args table we build up message.message.field as the column name.
    // This will append ".field" part to |prefix| and then remove it when it
    // goes out of scope.
    ScopedStringAppender scoped_prefix(field_descriptor.name(), prefix);

    // If this is not a message we can just immediately append |*prefix| as the
    // column name and get the value out of |field|. However if it is a message
    // we need to recurse into it.
    if (field_descriptor.type() !=
        protos::pbzero::FieldDescriptorProto::TYPE_MESSAGE) {
      const StringId id =
          context_->storage->InternString(base::StringView(*prefix));
      context_->args_tracker->AddArg(
          row, id, id, ConvertProtoTypeToVariadic(field_descriptor, field));
    } else {
      auto status = PutProtoIntoArgsTableInternal(
          field.as_bytes(), field_descriptor.resolved_type_name(),
          field_name_to_parsing_overrides, row, prefix);
      if (!status.ok()) {
        return status;
      }
    }
  }
  return util::OkStatus();
}

Variadic ProtoToArgsTable::ConvertProtoTypeToVariadic(
    const metrics::FieldDescriptor& descriptor,
    const protozero::Field& field) {
  using FieldDescriptorProto = protos::pbzero::FieldDescriptorProto;
  switch (descriptor.type()) {
    case FieldDescriptorProto::TYPE_INT32:
    case FieldDescriptorProto::TYPE_INT64:
    case FieldDescriptorProto::TYPE_SINT32:
    case FieldDescriptorProto::TYPE_SINT64:
    case FieldDescriptorProto::TYPE_SFIXED32:
    case FieldDescriptorProto::TYPE_SFIXED64:
      return Variadic::Integer(field.as_int64());
    case FieldDescriptorProto::TYPE_UINT32:
    case FieldDescriptorProto::TYPE_FIXED32:
    case FieldDescriptorProto::TYPE_UINT64:
    case FieldDescriptorProto::TYPE_FIXED64:
      return Variadic::UnsignedInteger(field.as_uint64());
    case FieldDescriptorProto::TYPE_BOOL:
      return Variadic::Boolean(field.as_bool());
    case FieldDescriptorProto::TYPE_DOUBLE:
      return Variadic::Real(field.as_double());
    case FieldDescriptorProto::TYPE_FLOAT:
      return Variadic::Real(static_cast<double>(field.as_float()));
    case FieldDescriptorProto::TYPE_STRING:
      return Variadic::String(
          context_->storage->InternString(field.as_string()));
    case FieldDescriptorProto::TYPE_ENUM:
      // Since we are using a small FieldDescriptor we don't actually know the
      // "string" values of the enum so we fall back on integers. If a user
      // desires human readable strings for their ENUM values they must
      // provide a ParsingOverride function to their call to
      // PutProtoIntoArgsTable.
      return Variadic::Integer(field.as_int64());
    default: {
      PERFETTO_FATAL(
          "Tried to write value of type field %s (in proto type "
          "%s) which has type enum %d",
          descriptor.name().c_str(), descriptor.resolved_type_name().c_str(),
          descriptor.type());
    }
  }
  return Variadic{};
}

std::unordered_map<std::string, ProtoToArgsTable::ParsingOverride>
GetChromeCompositorSchedulerStateOverrides() {
  std::unordered_map<std::string, ProtoToArgsTable::ParsingOverride> overrides;

  // Switch |source_location_iid| into its interned data varient.
  overrides.insert(std::make_pair(
      "source_location_iid",
      [](const metrics::ProtoDescriptor&, const protozero::Field& field,
         ProtoToArgsTable* const pb_to_args, RowId row, std::string* args_key) {
        auto* decoder =
            pb_to_args->sequence()
                .first->LookupInternedMessage<
                    protos::pbzero::InternedData::kSourceLocationsFieldNumber,
                    protos::pbzero::SourceLocation>(
                    pb_to_args->sequence().second, field.as_uint64());
        if (!decoder) {
          // Lookup failed fall back on default behaviour which will just put
          // the source_location_iid into the args table.
          return false;
        }
        AddStringToArgsTable("file_name", decoder->file_name(), pb_to_args, row,
                             args_key);
        AddStringToArgsTable("function_name", decoder->function_name(),
                             pb_to_args, row, args_key);

        ProtoToArgsTable::ScopedStringAppender scope("line_number", args_key);
        auto key = pb_to_args->context()->storage->InternString(
            base::StringView(*args_key));
        pb_to_args->args_tracker()->AddArg(
            row, key, key, Variadic::Integer(decoder->line_number()));
        // By returning false we expect this field to be handled like regular.
        return true;
      }));

  overrides.insert(std::make_pair(
      "inside_action",
      [](const metrics::ProtoDescriptor&, const protozero::Field& field,
         ProtoToArgsTable* const pb_to_args, RowId row, std::string* args_key) {
        auto action = static_cast<
            perfetto::protos::pbzero::ChromeCompositorSchedulerAction>(
            field.as_int32());
        auto str = ChromeCompositorActionToString(action);
        AddStringToArgsTable("inside_action",
                             protozero::ConstChars{str.data(), str.size()},
                             pb_to_args, row, args_key);
        return true;
      }));
  overrides.insert(std::make_pair(
      "next_action",
      [](const metrics::ProtoDescriptor&, const protozero::Field& field,
         ProtoToArgsTable* const pb_to_args, RowId row, std::string* args_key) {
        auto action = static_cast<
            perfetto::protos::pbzero::ChromeCompositorSchedulerAction>(
            field.as_int32());
        auto str = ChromeCompositorActionToString(action);
        AddStringToArgsTable("next_action",
                             protozero::ConstChars{str.data(), str.size()},
                             pb_to_args, row, args_key);
        return true;
      }));

  overrides.insert(std::make_pair(
      "deadline_mode",
      [](const metrics::ProtoDescriptor&, const protozero::Field& field,
         ProtoToArgsTable* const pb_to_args, RowId row, std::string* args_key) {
        auto mode = static_cast<
            perfetto::protos::pbzero::ChromeCompositorSchedulerState::
                BeginImplFrameDeadlineMode>(field.as_int32());
        auto str = ChromeCompositorDeadlineModeToString(mode);
        AddStringToArgsTable("deadline_mode",
                             protozero::ConstChars{str.data(), str.size()},
                             pb_to_args, row, args_key);
        return true;
      }));

  // TODO(nuskos): Handle the rest of the enums if we decide this is the best
  // way to get their string representations. In full proto we could do this
  // easily:
  //
  // "enum_field",
  // [](...) {
  //   auto val =
  //       pb_to_args->context()->
  //           storage->InternString(ProtoType::Enum_ToName(field.as_int64()));
  //   ProtoToArgsTable::ScopedStringAppender scoped("enum_field", args_key);
  //   auto key = pb_to_args->context()->storage->InternString(*args_key);
  //   AddArg(row, key, key, Variadic::String(val));
  //   return true;
  // }
  return overrides;
}

}  // namespace trace_processor
}  // namespace perfetto
