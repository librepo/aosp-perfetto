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

#include "tools/trace_to_text/symbolize_profile.h"

#include <map>
#include <set>
#include <string>
#include <vector>

#include <elf.h>
#include <inttypes.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "perfetto/protozero/proto_utils.h"

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/pipe.h"
#include "perfetto/ext/base/utils.h"

#include "tools/trace_to_text/local_symbolizer.h"
#include "tools/trace_to_text/profile_visitor.h"
#include "tools/trace_to_text/symbolizer.h"
#include "tools/trace_to_text/utils.h"

#include "perfetto/trace/profiling/profile_common.pb.h"
#include "perfetto/trace/profiling/profile_packet.pb.h"
#include "perfetto/trace/trace.pbzero.h"
#include "perfetto/trace/trace_packet.pb.h"

#include "perfetto/trace/interned_data/interned_data.pb.h"

namespace perfetto {
namespace trace_to_text {
namespace {

using ::protozero::proto_utils::kMessageLengthFieldSize;
using ::protozero::proto_utils::MakeTagLengthDelimited;
using ::protozero::proto_utils::WriteVarInt;

using ::perfetto::protos::Callstack;
using ::perfetto::protos::Frame;
using ::perfetto::protos::InternedData;
using ::perfetto::protos::InternedString;
using ::perfetto::protos::Mapping;
using ::perfetto::protos::ProfiledFrameSymbols;
using ::perfetto::protos::ProfilePacket;

void WriteTracePacket(const std::string& str, std::ostream* output) {
  constexpr char kPreamble =
      MakeTagLengthDelimited(protos::pbzero::Trace::kPacketFieldNumber);
  uint8_t length_field[10];
  uint8_t* end = WriteVarInt(str.size(), length_field);
  *output << kPreamble;
  *output << std::string(length_field, end);
  *output << str;
}

class SymbolizedTraceRewriter : public ProfileVisitor {
 public:
  SymbolizedTraceRewriter(Symbolizer* symbolizer) : symbolizer_(symbolizer) {}

  bool AddCallstack(const Callstack&) override { return true; }

  bool AddInternedString(const InternedString& string) override {
    interned_strings_.emplace(string.iid(), string.str());
    if (string.iid() > max_string_intern_id_)
      max_string_intern_id_ = string.iid();
    return true;
  }

  bool AddMapping(const Mapping& mapping) override {
    mappings_.emplace(mapping.iid(), ResolveMapping(mapping));
    return true;
  }

  bool AddFrame(const Frame& frame) override {
    auto it = mappings_.find(frame.mapping_id());
    if (it == mappings_.end()) {
      PERFETTO_ELOG("Invalid mapping.");
      return false;
    }
    const ResolvedMapping& mapping = it->second;
    auto result = symbolizer_->Symbolize(mapping.mapping_name, mapping.build_id,
                                         {frame.rel_pc()});
    if (!result.empty())
      result_[frame.iid()] = std::move(result[0]);
    return true;
  }

  void WriteResult(std::ostream* output, uint32_t seq_id) {
    std::map<std::string, uint64_t> new_interned_strings;
    protos::TracePacket intern_packet;
    intern_packet.set_trusted_packet_sequence_id(seq_id);
    protos::InternedData* interned_data = intern_packet.mutable_interned_data();
    for (const auto& p : result_) {
      const std::vector<SymbolizedFrame>& frames = p.second;
      for (const SymbolizedFrame& frame : frames) {
        uint64_t& id = new_interned_strings[frame.function_name];
        if (id == 0) {
          id = ++max_string_intern_id_;
          protos::InternedString* str = interned_data->add_function_names();
          str->set_iid(id);
          str->set_str(
              reinterpret_cast<const uint8_t*>(frame.function_name.c_str()),
              frame.function_name.size());
        }
      }
    }

    WriteTracePacket(intern_packet.SerializeAsString(), output);

    for (const auto& p : result_) {
      uint64_t frame_iid = p.first;
      const std::vector<SymbolizedFrame>& frames = p.second;
      protos::TracePacket packet;
      packet.set_trusted_packet_sequence_id(seq_id);
      protos::ProfiledFrameSymbols* sym =
          packet.mutable_profiled_frame_symbols();
      sym->set_frame_iid(static_cast<int64_t>(frame_iid));
      for (const SymbolizedFrame& frame : frames) {
        sym->add_function_name_id(
            static_cast<int64_t>(new_interned_strings[frame.function_name]));
        // TODO(fmayer): Add this information.
        sym->add_line_number(0);
        sym->add_file_name_id(0);
      }

      WriteTracePacket(packet.SerializeAsString(), output);
    }
  }

 private:
  struct ResolvedMapping {
    std::string mapping_name;
    std::string build_id;
  };

  std::string ResolveString(uint64_t iid) {
    auto it = interned_strings_.find(iid);
    if (it == interned_strings_.end())
      return {};
    return it->second;
  }

  ResolvedMapping ResolveMapping(const Mapping& mapping) {
    std::string path;
    for (uint64_t iid : mapping.path_string_ids()) {
      path += "/";
      path += ResolveString(iid);
    }
    return {std::move(path), ResolveString(mapping.build_id())};
  }

  Symbolizer* symbolizer_;

  std::map<uint64_t, std::string> interned_strings_;
  std::map<uint64_t, ResolvedMapping> mappings_;

  std::map<std::string, uint64_t> intern_table_;
  uint64_t max_string_intern_id_ = 0;

  std::map<uint64_t, std::vector<SymbolizedFrame>> result_;
};

}  // namespace

int SymbolizeProfile(std::istream* input, std::ostream* output) {
  LocalSymbolizer local_symbolizer(GetPerfettoBinaryPath());
  std::map<uint32_t, SymbolizedTraceRewriter> rewriters;

  bool success = VisitCompletePacket(
      input,
      [&local_symbolizer, &rewriters](
          uint32_t seq_id, const std::vector<ProfilePacket>& packet_fragments,
          const std::vector<InternedData>& interned_data) {
        auto it = rewriters.find(seq_id);
        if (it == rewriters.end())
          std::tie(it, std::ignore) =
              rewriters.emplace(seq_id, &local_symbolizer);

        SymbolizedTraceRewriter& rewriter = it->second;
        if (!rewriter.Visit(packet_fragments, interned_data))
          return false;
        return true;
      });
  if (!success)
    return 1;

  for (auto& p : rewriters) {
    uint32_t seq_id = p.first;
    SymbolizedTraceRewriter& rewriter = p.second;
    rewriter.WriteResult(output, seq_id);
  }
  return 0;
}

}  // namespace trace_to_text
}  // namespace perfetto
