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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_ARGS_TABLE_UTILS_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_ARGS_TABLE_UTILS_H_

#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/trace_processor/status.h"
#include "src/trace_processor/args_tracker.h"
#include "src/trace_processor/importers/proto/packet_sequence_state.h"
#include "src/trace_processor/metrics/descriptors.h"
#include "src/trace_processor/trace_storage.h"

namespace perfetto {
namespace trace_processor {
class ProtoToArgsTable {
 public:
  // This is invoked whenever a field_name matches a field determined to need
  // special parsing (see |field_name_to_parsing_overrides|).
  //
  // The |proto_descriptor| will tell you which proto you are in (in case this
  // field_name occurs in multiple protos) and |field| will provide the value.
  // If this |field_name| is not the one you want to handle return false and we
  // will skip this override.
  //
  // |pb_to_args| provides a bunch of useful geters that will provide access to
  // the TraceProcessContext, ArgsTracker, and PacketSequenceState. In addition
  // we provide the |row| to add any desired columns to and the current |prefix|
  // to which the field_name (or any desired overrides). At the end of the
  // ParsingOverride |args_key| must be exactly equal to what it was when it was
  // input to this function.
  using ParsingOverride = bool (*)(const metrics::ProtoDescriptor&,
                                   const protozero::Field&,
                                   ProtoToArgsTable* const,
                                   RowId,
                                   std::string*);

  // ScopedStringAppender will add |append| to |dest| when constructed and
  // erase |append| when it goes out of scope. Thus |dest| must be valid for the
  // entire lifetime of ScopedStringAppender.
  //
  // This is useful as we descend into a proto since the column names are just
  // append ".field_name" as we go lower.
  //
  // I.E. message1.message2.field_name1 is a column, but we'll then need to
  // append message1.message2.field_name2 afterwards so we only need to append
  // "field_name1" within some scope. This is public so people implementing a
  // ParsingOverride can follow this same behaviour.
  class ScopedStringAppender {
   public:
    ScopedStringAppender(const std::string& append, std::string* dest);
    ~ScopedStringAppender();

   private:
    size_t old_size_;
    std::string* str_;
  };

  // |sequence_state| and |sequence_state_generate| provide access to interning
  // data.
  // |context| provides access to storage.
  // |proto_descriptor_array| and |proto_descriptor_array_size| define the
  // compile time reflection of the proto we are outputing.
  // |args_tracker| is the access to the Args table.
  // |starting_prefix| will be prepended to all columns.
  // |prefix_size_hint| allows the class to upfront reserve the expected string
  // size needed.
  ProtoToArgsTable(PacketSequenceState* sequence_state,
                   size_t sequence_state_generation,
                   TraceProcessorContext* context,
                   std::string starting_prefix = "",
                   size_t prefix_size_hint = 64);

  // Adds a compile time reflection of a set of proto files. You must provide
  // the descriptor before attempting to parse this with
  // PutProtoIntoArgsTable().
  //
  // To generate |proto_descriptor_array| please see
  // tools/gen_binary_descriptors and ensure the proto you are interested is
  // listed as a whitelisted proto. You can then find your variable inside the
  // header location specified inside that python script.
  util::Status AddProtoFileDescriptor(const uint8_t* proto_descriptor_array,
                                      size_t proto_descriptor_array_size);

  // Given a view of bytes, that represent a serialized protozero message of
  // |type| we will parse each field into the Args table using RowId |row|.
  //
  // Returns on any error with a status describing the problem.
  //
  // Note:
  // |type| must be the fully qualified name, but with a '.' added to the
  // beginning. I.E. ".perfetto.protos.TrackEvent". And must match one of the
  // descriptor already added through |AddProtoFileDescriptor|.
  //
  // IMPORTANT currently bytes fields are not supported and repeated fields do
  // not properly use key/flat_key in the args table.
  util::Status PutProtoIntoArgsTable(
      const protozero::ConstBytes& cb,
      const std::string& type,
      const std::unordered_map<std::string, ParsingOverride>&
          field_name_to_parsing_overrides,
      RowId row);

  TraceProcessorContext* context() { return context_; }
  ArgsTracker* args_tracker() { return args_tracker_; }
  const std::pair<PacketSequenceState*, size_t>& sequence() {
    return sequence_;
  }

 private:
  util::Status PutProtoIntoArgsTableInternal(
      const protozero::ConstBytes& cb,
      const std::string& type,
      const std::unordered_map<std::string, ParsingOverride>&
          field_name_to_parsing_overrides,
      RowId row,
      std::string* prefix);

  Variadic ConvertProtoTypeToVariadic(
      const metrics::FieldDescriptor& descriptor,
      const protozero::Field& field);

  std::pair<PacketSequenceState*, size_t> sequence_;
  TraceProcessorContext* context_;
  metrics::DescriptorPool pool_;
  ArgsTracker* args_tracker_;
  std::string prefix_;
};

// Returns all the overrides needed to parse ChromeCompositorSchedulerState
// proto in a fully human readable way.
//
// TODO(nuskos): Consider where this should live. Perhaps these functions should
// live in a separate file so users of args_table_utils don't need to see this
// symbol.
std::unordered_map<std::string, ProtoToArgsTable::ParsingOverride>
GetChromeCompositorSchedulerStateOverrides();

}  // namespace trace_processor
}  // namespace perfetto
#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_ARGS_TABLE_UTILS_H_
