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

#include "src/trace_processor/importers/proto/winscope/protolog_parser.h"
#include "src/trace_processor/importers/proto/winscope/protolog_interned_data_tracker.h"
#include "src/trace_processor/importers/proto/winscope/protolog_messages_tracker.h"

#include "protos/perfetto/trace/android/protolog.pbzero.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_common.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_packet.pbzero.h"
#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/proto/packet_sequence_state_generation.h"
#include "src/trace_processor/importers/proto/winscope/winscope.descriptor.h"
#include "src/trace_processor/importers/proto/winscope/winscope_args_parser.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include <sstream>

namespace perfetto {
namespace trace_processor {

ProtoLogParser::ProtoLogParser(TraceProcessorContext* context)
    : context_(context), args_parser_{pool_} {
  pool_.AddFromFileDescriptorSet(kWinscopeDescriptor.data(),
                                 kWinscopeDescriptor.size());
}

// TODO: Parse string interned message

void ProtoLogParser::ParseInternedStrings(
    PacketSequenceStateGeneration* sequence_state,
    protozero::ConstBytes blob) {
  (void)blob;
  (void)sequence_state;

  protos::pbzero::InternedData::Decoder interned_data(blob);

  if (!interned_data.has_protolog_string_args()) {
    return;
  }

  for (auto it = interned_data.protolog_string_args(); it; ++it) {
    protos::pbzero::InternedString::Decoder entry(*it);

    const char* str = reinterpret_cast<const char*>(entry.str().data);
    auto str_view = base::StringView(str, entry.str().size);

    // TODO: Use our protolog_interned_data_tracker instead? or no need?
    // sequence_state->state()->sequence_stack_profile_tracker().AddString(
    //   entry.iid(), str_view
    // );

    // PERFETTO_ELOG("GOT MESSAGE TO INTERN %lu :: %s", entry.iid(),
    // str_view.ToStdString().c_str());

    context_->storage->InternString(str_view);

    // TODO: Shouldn't need this
    sequence_state->state()->InternMessage(
        protos::pbzero::InternedData::kProtologStringArgsFieldNumber,
        TraceBlobView(TraceBlob::CopyFrom(str_view.data(), str_view.size())));

    // PERFETTO_ELOG("\t\tInterned message");

    // sequence_state->state()->InternMessage(
    //   protos::pbzero::InternedData::kProtologStringArgsFieldNumber,

    // );

    // const char* str = reinterpret_cast<const char*>(entry.str().data);
    // auto str_view = base::StringView(str, entry.str().size);
    // sequence_state->state()->sequence_stack_profile_tracker().AddString(
    //     entry.iid(), str_view);
  }
}

void ProtoLogParser::ParseProtoLogMessage(
    PacketSequenceStateGeneration* sequence_state,
    protozero::ConstBytes blob) {
  PERFETTO_ELOG("START ParseProtoLogMessage");
  protos::pbzero::ProtoLogMessage::Decoder protolog_message(blob);

  std::vector<int64_t> sint64_params;
  for (auto it = protolog_message.sint64_params(); it; ++it) {
    sint64_params.emplace_back(*it);
  }

  std::vector<double> double_params;
  for (auto it = protolog_message.double_params(); it; ++it) {
    double_params.emplace_back(*it);
  }

  std::vector<bool> boolean_params;
  for (auto it = protolog_message.boolean_params(); it; ++it) {
    boolean_params.emplace_back(*it);
  }

  std::vector<std::string> string_params;
  if (protolog_message.has_interned_str_params()) {
    if (sequence_state->state()->IsIncrementalStateValid()) {
      for (auto it = protolog_message.interned_str_params(); it; ++it) {
        auto decoder =
            sequence_state->state()
                ->current_generation()
                ->LookupInternedMessage<protos::pbzero::InternedData::
                                            kProtologStringArgsFieldNumber,
                                        protos::pbzero::InternedString>(
                    it.field().as_uint32());

        if (!decoder) {
          // This shouldn't happen since we already checked the incremental
          // state is valid.
          // TODO: Throw error.
        }

        string_params.emplace_back(decoder->str().ToStdString());
      }
    } else {
      // If the incremental state is not valid we will not be able to decode
      // the interned strings correctly with 100% certainty so we will provide
      // string parameters that are not decoded.
      string_params.emplace_back(std::string("<MISSING_STR_ARG>"));
    }
  }

  auto* protolog_table = context_->storage->mutable_protolog_table();

  tables::ProtoLogTable::Row row;
  auto row_id = protolog_table->Insert(row).id;

  auto protolog_message_tracker =
      ProtoLogMessagesTracker::GetOrCreate(context_);
  struct ProtoLogMessagesTracker::TrackedProtoLogMessage tracked_message = {
      protolog_message.message_id(), std::move(sint64_params),
      std::move(double_params),      std::move(boolean_params),
      std::move(string_params),      row_id};
  protolog_message_tracker->TrackMessage(std::move(tracked_message));
  PERFETTO_ELOG("\tSTORING tracked message %lu", protolog_message.message_id());

  PERFETTO_ELOG("END ParseProtoLogMessage");
}

void ProtoLogParser::ParseProtoLogViewerConfig(protozero::ConstBytes blob) {
  PERFETTO_ELOG("START ParseProtoLogViewerConfig");
  auto* protolog_table = context_->storage->mutable_protolog_table();

  protos::pbzero::ProtoLogViewerConfig::Decoder protolog_viewer_config(blob);

  auto protolog_message_tracker =
      ProtoLogMessagesTracker::GetOrCreate(context_);

  for (auto it = protolog_viewer_config.messages(); it; ++it) {
    protos::pbzero::ProtoLogViewerConfig::MessageData::Decoder message_data(
        *it);

    message_data.message();
    message_data.level();
    message_data.group_id();

    PERFETTO_ELOG("\tGetting tracked message %lu", message_data.message_id());
    auto tracked_messages_opt =
        protolog_message_tracker->GetTrackedMessagesByMessageId(
            message_data.message_id());
    PERFETTO_ELOG("\t\thas value? %b", tracked_messages_opt.has_value());

    if (tracked_messages_opt.has_value()) {
      for (const auto& tracked_message : tracked_messages_opt.value().get()) {
        auto formatted_message = FormatMessage(
            message_data.message().ToStdString(), tracked_message.sint64_params,
            tracked_message.double_params, tracked_message.boolean_params,
            tracked_message.string_params);

        PERFETTO_ELOG("formatted_message = %s", formatted_message.c_str());

        auto row =
            protolog_table->FindById(tracked_message.table_row_id).value();
        auto message = context_->storage->InternString(
            base::StringView(std::move(formatted_message)));
        row.set_message(message);
      }
    }
  }
  PERFETTO_ELOG("END ParseProtoLogViewerConfig");
}

std::string ProtoLogParser::FormatMessage(
    const std::string message,
    const std::vector<int64_t>& sint64_params,
    const std::vector<double>& double_params,
    const std::vector<bool>& boolean_params,
    const std::vector<std::string>& string_params) {
  std::stringstream ss;

  auto sint64_params_itr = sint64_params.begin();
  auto double_params_itr = double_params.begin();
  auto boolean_params_itr = boolean_params.begin();
  auto str_params_itr = string_params.begin();

  PERFETTO_ELOG("Formatting message");

  for (size_t i = 0; i < message.length();) {
    if (message.at(i) == '%') {
      switch (message.at(i + 1)) {
        case '%':
          ss << '%';
          break;
        case 'd':
          PERFETTO_ELOG("Formatting d");
          ss << std::dec << *sint64_params_itr;
          ++sint64_params_itr;
          break;
        case 'o':
          PERFETTO_ELOG("Formatting o");
          ss << std::oct << *sint64_params_itr;
          ++sint64_params_itr;
          break;
        case 'x':
          PERFETTO_ELOG("Formatting x");
          ss << std::hex << *sint64_params_itr;
          ++sint64_params_itr;
          break;
        case 'f':
          PERFETTO_ELOG("Formatting f");
          ss << std::fixed << *sint64_params_itr;
          ++sint64_params_itr;
          break;
        case 'e':
          PERFETTO_ELOG("Formatting e");
          ss << std::scientific << *double_params_itr;
          ++double_params_itr;
          break;
        case 'g':
          ss << std::defaultfloat << *double_params_itr;
          ++double_params_itr;
          break;
        case 's':
          ss << *str_params_itr;
          ++str_params_itr;
          break;
        case 'b':
          ss << (*boolean_params_itr ? "true" : "false");
          ++boolean_params_itr;
          break;
        default: {
        }
          // Should never happen - protologtool checks for that
          // throw std::runtime_error("Invalid format string conversion" +
          // std::string(1, message.at(i + 1)));
      }

      i += 2;
    } else {
      ss << message[i];
      i += 1;
    }
  }

  PERFETTO_ELOG("Formatting SUCCESS");

  return ss.str();
}

}  // namespace trace_processor
}  // namespace perfetto
