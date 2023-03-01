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

#include "src/trace_processor/util/flamegraph_builder.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/no_destructor.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/protozero/field.h"
#include "protos/perfetto/trace_processor/blob.pbzero.h"
#include "protos/third_party/pprof/profile.pbzero.h"

namespace perfetto {
namespace trace_processor {
namespace {

using ::perfetto::protos::pbzero::Flamegraph;
using ::perfetto::third_party::perftools::profiles::pbzero::Function;
using ::perfetto::third_party::perftools::profiles::pbzero::Line;
using ::perfetto::third_party::perftools::profiles::pbzero::Location;
using ::perfetto::third_party::perftools::profiles::pbzero::Profile;
using ::perfetto::third_party::perftools::profiles::pbzero::Sample;
using ::perfetto::third_party::perftools::profiles::pbzero::ValueType;

Flamegraph::Metric::Unit GetUnit(base::StringView unit) {
  base::NoDestructor<std::unordered_map<std::string, Flamegraph::Metric::Unit>>
      kMapping(std::unordered_map<std::string, Flamegraph::Metric::Unit>{
          {"NS", Flamegraph::Metric::Unit::NANOSECONDS},
          {"NANOSECONDS", Flamegraph::Metric::Unit::NANOSECONDS},
          {"US", Flamegraph::Metric::Unit::MICROSECONDS},
          {"MICROSECONDS", Flamegraph::Metric::Unit::MICROSECONDS},
          {"MS", Flamegraph::Metric::Unit::MILLISECONDS},
          {"MILLISECONDS", Flamegraph::Metric::Unit::MILLISECONDS},
          {"S", Flamegraph::Metric::Unit::SECONDS},
          {"SECONDS", Flamegraph::Metric::Unit::SECONDS},
          {"B", Flamegraph::Metric::Unit::BYTES},
          {"BYTES", Flamegraph::Metric::Unit::BYTES},
          {"KIB", Flamegraph::Metric::Unit::KIBIBYTES},
          {"KIBIBYTES", Flamegraph::Metric::Unit::KIBIBYTES},
          {"MIB", Flamegraph::Metric::Unit::MEBIBYTES},
          {"MEBIBYTES", Flamegraph::Metric::Unit::MEBIBYTES},
          {"COUNT", Flamegraph::Metric::Unit::COUNT}});

  auto it = kMapping.ref().find(base::ToUpper(unit.ToStdString()));

  if (it != kMapping.ref().end()) {
    return it->second;
  }

  return Flamegraph::Metric::Unit::UNKNOWN;
}
using StringTable = std::unordered_map<int64_t, ::protozero::ConstChars>;

StringTable GetStringTable(const Profile::Decoder& profile) {
  std::unordered_map<int64_t, ::protozero::ConstChars> string_table;
  int64_t string_id = 0;
  for (auto it = profile.string_table(); it; ++it) {
    string_table.insert({string_id++, *it});
  }
  return string_table;
}

std::vector<std::pair<base::StringView, Flamegraph::Metric::Unit>>
GetValueTypes(const Profile::Decoder& profile,
              const StringTable& string_table) {
  std::vector<std::pair<base::StringView, Flamegraph::Metric::Unit>>
      value_types;
  for (auto it = profile.sample_type(); it; ++it) {
    ValueType::Decoder value_type(*it);
    value_types.push_back({string_table.at(value_type.type()),
                           GetUnit(string_table.at(value_type.unit()))});
  }
  return value_types;
}

std::unordered_map<uint64_t, ::protozero::ConstChars> GetFunctionNames(
    const Profile::Decoder& profile,
    const StringTable& string_table) {
  std::unordered_map<uint64_t, ::protozero::ConstChars> functions;
  for (auto it = profile.function(); it; ++it) {
    Function::Decoder func(*it);
    int64_t name_id = func.has_name() ? func.name() : func.system_name();
    functions.insert({func.id(), string_table.at(name_id)});
  }
  return functions;
}

struct Node {
  std::vector<uint64_t> values;
  std::unordered_map<base::StringView, Node> children;
};

class FlamegraphBuilder {
 public:
  explicit FlamegraphBuilder(const Profile::Decoder& profile) {
    const StringTable string_table = GetStringTable(profile);
    value_types_ = GetValueTypes(profile, string_table);

    std::unordered_map<uint64_t, ::protozero::ConstChars> function_names =
        GetFunctionNames(profile, string_table);

    for (auto i = profile.location(); i; ++i) {
      Location::Decoder loc_dec(*i);
      auto& location = locations_[loc_dec.id()];
      if (!loc_dec.has_line()) {
        location.push_back(base::StringView(
            *strings_.insert(base::Uint64ToHexString(loc_dec.address()))
                 .first));
        continue;
      }
      std::vector<uint64_t> function_ids;
      for (auto j = loc_dec.line(); j; ++j) {
        Line::Decoder line(*j);
        function_ids.push_back(line.function_id());
      }
      std::transform(function_ids.rbegin(), function_ids.rend(),
                     std::back_inserter(location), [&](uint64_t function_id) {
                       return function_names.at(function_id);
                     });
    }
  }

  void AddSample(const Sample::Decoder& sample, bool* parse_error_ptr) {
    Node& node = GetNodeForSample(sample, parse_error_ptr);
    if (*parse_error_ptr) {
      return;
    }
    node.values.resize(value_types_.size());

    std::transform(node.values.begin(), node.values.end(),
                   sample.value(parse_error_ptr), node.values.begin(),
                   std::plus<int64_t>());
  }

  void WriteToProto(protos::pbzero::Flamegraph& pb) const {
    WriteMetricsToProto(pb);
    WriteChildNodesToProto(root_, *pb.set_root());
  }

 private:
  Node& GetNodeForSample(const Sample::Decoder& sample, bool* parse_error_ptr) {
    Node* node = &root_;
    std::vector<uint64_t> location_ids;
    for (auto it = sample.location_id(parse_error_ptr); it; ++it) {
      location_ids.push_back(*it);
    }

    for (auto location_id = location_ids.rbegin();
         location_id != location_ids.rend(); ++location_id) {
      node = GetChildNodeForLocation(node, *location_id);
    }

    return *node;
  }

  Node* GetChildNodeForLocation(Node* node, uint64_t location_id) {
    for (const auto& name : locations_.at(location_id)) {
      node = &node->children[name];
    }
    return node;
  }

  void WriteMetricsToProto(protos::pbzero::Flamegraph& pb) const {
    for (const auto& value_type : value_types_) {
      auto* metric = pb.add_metric();
      metric->set_display_name(value_type.first.data(),
                               value_type.first.size());
      metric->set_unit(value_type.second);
    }
  }

  void WriteChildNodesToProto(const Node& node,
                              protos::pbzero::Flamegraph::Node& pb) const {
    for (const auto& entry : node.children) {
      auto* n = pb.add_children();
      n->set_name(entry.first.data(), entry.first.size());
      protozero::PackedVarInt v;
      for (uint64_t value : entry.second.values) {
        v.Append(value);
      }
      n->set_self_values(v);
      WriteChildNodesToProto(entry.second, *n);
    }
  }

  std::vector<std::pair<base::StringView, Flamegraph::Metric::Unit>>
      value_types_;
  std::unordered_set<std::string> strings_;
  std::unordered_map<uint64_t, std::vector<base::StringView>> locations_;
  Node root_;
};

}  // namespace

base::Status ConvertProfileToFlamegraph(
    ::protozero::ConstBytes serialized_profile,
    Flamegraph& pb) {
  Profile::Decoder profile(serialized_profile);
  FlamegraphBuilder builder(profile);
  for (auto it = profile.sample(); it; ++it) {
    Sample::Decoder sample(*it);
    bool parse_error_ptr = false;
    builder.AddSample(sample, &parse_error_ptr);
    if (parse_error_ptr) {
      return base::ErrStatus("Failed to parse serialized Profile");
    }
  }

  builder.WriteToProto(pb);
  return base::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
