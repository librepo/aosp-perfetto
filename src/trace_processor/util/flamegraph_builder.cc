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

#include <unordered_map>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/no_destructor.h"
#include "perfetto/ext/base/string_utils.h"
#include "protos/perfetto/trace_processor/blob.pbzero.h"
#include "protos/third_party/pprof/profile.gen.h"

namespace perfetto {
namespace trace_processor {
namespace {

using ::perfetto::protos::pbzero::Flamegraph;
using ::perfetto::third_party::perftools::profiles::gen::Function;
using ::perfetto::third_party::perftools::profiles::gen::Location;
using ::perfetto::third_party::perftools::profiles::gen::Profile;
using ::perfetto::third_party::perftools::profiles::gen::Sample;

Flamegraph::Metric::Unit GetUnit(const std::string& unit) {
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

  auto it = kMapping.ref().find(base::ToUpper(unit));

  if (it != kMapping.ref().end()) {
    return it->second;
  }

  return Flamegraph::Metric::Unit::UNKNOWN;
}

struct Node {
  std::vector<uint64_t> values;
  std::unordered_map<std::string, Node> children;
};

class FlamegraphBuilder {
 public:
  explicit FlamegraphBuilder(const Profile* profile) : profile_(*profile) {
    for (const auto& f : profile_.function()) {
      functions_.insert({f.id(), f});
    }

    for (const auto& loc : profile_.location()) {
      locations_.insert({loc.id(), loc});
    }
  }

  void AddSample(const Sample& sample) {
    Node& node = GetNodeForSample(sample);
    node.values.resize(sample.value().size());
    std::transform(node.values.begin(), node.values.end(),
                   sample.value().begin(), node.values.begin(),
                   std::plus<int64_t>());
  }

  void WriteToProto(protos::pbzero::Flamegraph& pb) const {
    WriteMetricsToProto(pb);
    WriteChildNodesToProto(root_, *pb.set_root());
  }

 private:
  Node& GetNodeForSample(const Sample& sample) {
    Node* node = &root_;
    for (auto loc_id = sample.location_id().rbegin();
         loc_id != sample.location_id().rend(); ++loc_id) {
      node = GetChildNodeForLocation(node, locations_.at(*loc_id));
    }

    return *node;
  }

  Node* GetChildNodeForLocation(Node* node, const Location& location) {
    if (location.line().empty()) {
      return &node->children[base::Uint64ToHexString(location.address())];
    }

    for (auto line = location.line().rbegin(); line != location.line().crend();
         ++line) {
      const auto& func = functions_.at(line->function_id());
      int64_t name_id = func.has_name() ? func.name() : func.system_name();
      node = &node->children[GetString(name_id)];
    }
    return node;
  }

  void WriteMetricsToProto(protos::pbzero::Flamegraph& pb) const {
    for (const auto& value_type : profile_.sample_type()) {
      auto* metric = pb.add_metric();
      metric->set_display_name(GetString(value_type.type()));
      metric->set_unit(GetUnit(GetString(value_type.unit())));
    }
  }

  void WriteChildNodesToProto(const Node& node,
                              protos::pbzero::Flamegraph::Node& pb) const {
    for (const auto& entry : node.children) {
      auto* n = pb.add_children();
      n->set_name(entry.first);
      protozero::PackedVarInt v;
      for (uint64_t value : entry.second.values) {
        v.Append(value);
      }
      n->set_self_values(v);
      WriteChildNodesToProto(entry.second, *n);
    }
  }

  const std::string& GetString(int64_t id) const {
    return profile_.string_table()[static_cast<size_t>(id)];
  }

  const Profile& profile_;
  std::unordered_map<uint64_t, const Function&> functions_;
  std::unordered_map<uint64_t, const Location&> locations_;
  Node root_;
};

}  // namespace

base::Status ConvertProfileToFlamegraph(
    ::protozero::ConstBytes serialized_profile,
    Flamegraph& pb) {
  Profile profile;
  if (!profile.ParseFromArray(serialized_profile.data,
                              serialized_profile.size)) {
    return base::ErrStatus("Failed to parse serialized Profile");
  }
  FlamegraphBuilder builder(&profile);
  for (const auto& sample : profile.sample()) {
    builder.AddSample(sample);
  }

  builder.WriteToProto(pb);
  return base::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
