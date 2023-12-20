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
#include "src/trace_processor/importers/proto/winscope/shell_transitions_tracker.h"

#include "protos/perfetto/trace/android/shell_transition.pbzero.h"
#include "src/trace_processor/importers/common/args_tracker.h"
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

void ProtoLogParser::ParseProtoLogMessage(protozero::ConstBytes blob) {
  auto* protolog_table = context_->storage->mutable_protolog_table();

  protos::pbzero::ProtoLogMessage::Decoder protolog_message(blob);

  // protolog_message.message_hash();
  // TODO: use message hash to get message from config
  std::string unformatted_msg = "";  // TODO: Get

  auto formatted_msg =
      FormatMessage(unformatted_msg, std::move(protolog_message));

  tables::ProtoLogTable::Row row;
  row.message = std::move(formatted_msg);
}

std::string ProtoLogParser::FormatMessage(
    std::string message,
    protos::pbzero::ProtoLogMessage::Decoder protolog_message) {
  std::stringstream ss;
  int strParamsIdx = 0;
  int sint64ParamsIdx = 0;
  int doubleParamsIdx = 0;
  int booleanParamsIdx = 0;

  for (int i = 0; i < message.length();) {
    if (message[i] == '%') {
      switch (message[i + 1]) {
        case '%':
          ss << '%';
          break;
        case 'd':
          ss << protolog_message.sint64_params()[sint64ParamsIdx++].toString(
              10);
          break;
        case 'o':
          ss << protolog_message.sint64_params()[sint64ParamsIdx++].toString(8);
          break;
        case 'x':
          ss << protolog_message.sint64_params()[sint64ParamsIdx++].toString(
              16);
          break;
        case 'f':
          ss << protolog_message.double_params()[doubleParamsIdx++].toFixed(6);
          break;
        case 'e':
          ss << protolog_message.double_params()[doubleParamsIdx++]
                    .toExponential();
          break;
        case 'g':
          ss << protolog_message.double_params()[doubleParamsIdx++].toString();
          break;
        case 's':
          // TODO: Get string from interned table if possible
          ss << protolog_message.interned_str_params()[strParamsIdx++];
          break;
        case 'b':
          ss << protolog_message.boolean_params()[booleanParamsIdx++]
                    .toString();
          break;
        default:
          // Should never happen - protologtool checks for that
          throw std::exception('Invalid format string conversion: ' +
                               message[i + 1]);
      }

      i += 2;
    } else {
      ss << message[i];
      i += 1;
    }
  }

  return ss.str();
}

}  // namespace trace_processor
}  // namespace perfetto
