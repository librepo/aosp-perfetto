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

#include "src/trace_processor/importers/proto/winscope/deinterning_args_parser.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_common.pbzero.h"
#include "src/trace_processor/importers/proto/packet_sequence_state_generation.h"

namespace perfetto {
namespace trace_processor {

DeinterningArgsParser::DeinterningArgsParser(
    int64_t packet_timestamp,
    ArgsTracker::BoundInserter& inserter,
    TraceStorage& storage,
    PacketSequenceStateGeneration* sequence_state)
    : ArgsParser(packet_timestamp, inserter, storage, sequence_state) {}

void DeinterningArgsParser::AddInteger(const Key& key, int64_t value) {
  if (TryDeinterning(key, static_cast<uint64_t>(value))) {
    return;
  }

  ArgsParser::AddInteger(key, value);

  PERFETTO_ELOG("integer key: %s, flat_key: %s", key.key.c_str(),
                key.flat_key.c_str());
}

void DeinterningArgsParser::AddUnsignedInteger(const Key& key, uint64_t value) {
  if (TryDeinterning(key, value)) {
    return;
  }

  ArgsParser::AddUnsignedInteger(key, value);

  PERFETTO_ELOG("unsigned integer key: %s, flat_key: %s", key.key.c_str(),
                key.flat_key.c_str());
}

bool DeinterningArgsParser::TryDeinterning(const Key& key, uint64_t iid) {
  bool is_interned_field = base::EndsWith(key.key, "_iid");
  if (!is_interned_field) {
    return false;
  }

  auto* decoder =
      seq_state()
          ->LookupInternedMessage<
              protos::pbzero::InternedData::kViewcaptureStringsFieldNumber,
              protos::pbzero::InternedString>(iid);
  if (!decoder) {
    // TODO: handle
    // string_params.emplace_back("<ERROR>");
    // context_->storage->IncrementStats(
    //         stats::winscope_protolog_missing_interned_arg_parse_errors);
    return false;
  }

  const auto deintern_key = key.key.substr(0, key.key.size() - 4);
  const auto deintern_flat_key =
      key.flat_key.substr(0, key.flat_key.size() - 4);
  const auto deintern_val = protozero::ConstChars{
      reinterpret_cast<const char*>(decoder->str().data), decoder->str().size};

  ArgsParser::AddString(Key{deintern_flat_key, deintern_key}, deintern_val);

  PERFETTO_ELOG("deinterned key: %s, flat_key: %s" /* value: %s"*/,
                deintern_key.data(),
                deintern_flat_key.data() /*, deintern_val.data()*/);

  return true;
}

}  // namespace trace_processor
}  // namespace perfetto
