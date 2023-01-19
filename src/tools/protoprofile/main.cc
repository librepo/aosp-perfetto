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

#include <algorithm>
#include <cstdint>
#include <vector>

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/trace_processor/read_trace.h"
#include "perfetto/trace_processor/trace_processor.h"

#include "protos/third_party/pprof/profile.pbzero.h"

namespace perfetto {
namespace protoprofile {
namespace {

class PprofProfileComputer {
 public:
  PprofProfileComputer(trace_processor::TraceProcessor* trace_processor)
      : trace_processor_(trace_processor) {
    PERFETTO_CHECK(InternString("") == 0);
  }

  trace_processor::util::Status Compute() {
    trace_processor::util::Status status = ExportNodeLocations();
    if (!status.ok())
      return status;
    status = ExportAnnotationLocations();
    if (!status.ok())
      return status;
    return ExportSamples();
  }

  std::string SerializeAsString() { return profile_.SerializeAsString(); }

 private:
  void ExportLocation(size_t index, std::string name) {
    auto* location = profile_->add_location();
    location->set_id(static_cast<uint64_t>(index));

    auto* line = location->add_line();
    line->set_function_id(static_cast<uint64_t>(index));

    auto* function = profile_->add_function();
    function->set_id(static_cast<uint64_t>(index));
    function->set_name(InternString(name));
  }

  trace_processor::util::Status ExportNodeLocations() {
    constexpr char kTraceProtoPathQuery[] =
        R"(SELECT parent_id, field_type, field_name, arg_set_id
           FROM experimental_proto_path)";
    PERFETTO_CHECK(node_parent_.empty());
    auto it = trace_processor_->ExecuteQuery(kTraceProtoPathQuery);
    while (it.Next()) {
      size_t index = node_parent_.size() + 1;
      if (!it.Get(0).is_null())
        node_parent_.push_back(it.Get(0).AsLong());
      else
        node_parent_.push_back(base::nullopt);

      std::string node = it.Get(1).AsString();
      if (!it.Get(2).is_null())
        node += it.Get(2).AsString();
      ExportLocation(index, node);

      if (!it.Get(3).is_null())
        node_args_.push_back(it.Get(3).AsLong());
      else
        node_args_.push_back(base::nullopt);
    }
    if (!it.Status().ok()) {
      return base::ErrStatus(
          "Trace Processor error: %s, while executing query: %s",
          it.Status().message().c_str(), kTraceProtoPathQuery);
    }
    return base::OkStatus();
  }

  trace_processor::util::Status ExportAnnotationLocations() {
    constexpr char kTraceProtoAnnotationQuery[] =
        R"(SELECT node.arg_set_id,
        category_arg.string_value as event_category,
        name_arg.string_value as event_name
        FROM experimental_proto_path as node
        JOIN args as category_arg on node.arg_set_id = category_arg.arg_set_id
        JOIN args as name_arg on node.arg_set_id = name_arg.arg_set_id
        WHERE category_arg.key = 'event.category'
        AND name_arg.key = 'event.name'
        GROUP BY node.arg_set_id, event_category, event_name)";
    auto it = trace_processor_->ExecuteQuery(kTraceProtoAnnotationQuery);
    size_t index = node_parent_.size() + 1;
    while (it.Next()) {
      std::vector<uint64_t> location_ids;
      if (!it.Get(1).is_null()) {
        ExportLocation(index,
                       std::string("event.category:") + it.Get(1).AsString());
        location_ids.push_back(index++);
      }
      if (!it.Get(2).is_null()) {
        ExportLocation(index,
                       std::string("event.name:") + it.Get(2).AsString());
        location_ids.push_back(index++);
      }
      arg_set_to_locations_.Insert(it.Get(0).AsLong(), std::move(location_ids));
    }
    if (!it.Status().ok()) {
      return base::ErrStatus(
          "Trace Processor error: %s, while executing query: %s",
          it.Status().message().c_str(), kTraceProtoAnnotationQuery);
    }
    return base::OkStatus();
  }

  trace_processor::util::Status ExportSamples() {
    auto* size_sample_type = profile_->add_sample_type();
    size_sample_type->set_type(InternString("total_size"));
    size_sample_type->set_unit(InternString("bytes"));

    auto* count_sample_type = profile_->add_sample_type();
    count_sample_type->set_type(InternString("total_count"));
    count_sample_type->set_unit(InternString("protos"));

    constexpr char kTraceProtoFieldSizesQuery[] =
        R"(SELECT path_id, size, count FROM experimental_proto_content)";
    auto it = trace_processor_->ExecuteQuery(kTraceProtoFieldSizesQuery);
    while (it.Next()) {
      auto* sample = profile_->add_sample();

      protozero::PackedVarInt location_ids;
      for (base::Optional<int64_t> id = it.Get(0).AsLong(); id.has_value();
           id = node_parent_[static_cast<uint64_t>(*id)]) {
        location_ids.Append(*id + 1);
        // Append annotations as frames.
        auto arg_set_id = node_args_[static_cast<uint64_t>(*id)];
        if (!arg_set_id)
          continue;
        auto arg_locations = arg_set_to_locations_.Find(*arg_set_id);
        if (!arg_locations)
          continue;
        for (auto location_id : *arg_locations) {
          location_ids.Append(location_id);
        }
      }
      sample->set_location_id(location_ids);

      protozero::PackedVarInt values;
      values.Append(static_cast<int64_t>(it.Get(1).AsLong()));
      values.Append(static_cast<int64_t>(it.Get(2).AsLong()));
      sample->set_value(values);
    }
    if (!it.Status().ok()) {
      return base::ErrStatus(
          "Trace Processor error: %s, while executing query: %s",
          it.Status().message().c_str(), kTraceProtoFieldSizesQuery);
    }
    for (size_t i = 0; i < strings_.size(); i++) {
      profile_->add_string_table(strings_[i]);
    }
    return base::OkStatus();
  }

  int InternString(const std::string& str);

  trace_processor::TraceProcessor* trace_processor_;
  protozero::HeapBuffered<third_party::perftools::profiles::pbzero::Profile>
      profile_;

  // Interned strings:
  std::vector<std::string> strings_;
  base::FlatHashMap<std::string, int> string_to_id_;

  std::vector<base::Optional<int64_t>> node_parent_;
  std::vector<base::Optional<int64_t>> node_args_;
  base::FlatHashMap<int64_t, std::vector<uint64_t>> arg_set_to_locations_;
};

int PprofProfileComputer::InternString(const std::string& s) {
  auto val = string_to_id_.Find(s);
  if (val) {
    return *val;
  }
  strings_.push_back(s);
  int id = static_cast<int>(strings_.size() - 1);
  string_to_id_[s] = id;
  return id;
}

int PrintUsage(int, const char** argv) {
  fprintf(stderr, "Usage: %s INPUT_PATH OUTPUT_PATH\n", argv[0]);
  return 1;
}

int Main(int argc, const char** argv) {
  if (argc != 3)
    return PrintUsage(argc, argv);

  const char* input_path = argv[1];
  const char* output_path = argv[2];

  trace_processor::Config config;
  config.analyze_trace_proto_content = true;
  std::unique_ptr<trace_processor::TraceProcessor> tp =
      trace_processor::TraceProcessor::CreateInstance(config);
  double size_mb = 0;
  base::Status read_status = trace_processor::ReadTrace(
      tp.get(), input_path, [&size_mb](size_t parsed_size) {
        size_mb = static_cast<double>(parsed_size) / 1E6;
        fprintf(stderr, "\rLoading trace: %.2f MB\r", size_mb);
      });
  if (!read_status.ok()) {
    PERFETTO_ELOG("Could not open input path (%s)", input_path);
    return 1;
  }

  PprofProfileComputer computer(tp.get());
  trace_processor::util::Status compute_status = computer.Compute();
  if (!compute_status.ok()) {
    PERFETTO_ELOG("Could not compute Profile: %s", compute_status.c_message());
    return 1;
  }
  auto out = computer.SerializeAsString();

  base::ScopedFile output_fd =
      base::OpenFile(output_path, O_WRONLY | O_TRUNC | O_CREAT, 0600);
  if (!output_fd) {
    PERFETTO_ELOG("Could not open output path (%s)", output_path);
    return 1;
  }
  base::WriteAll(output_fd.get(), out.data(), out.size());
  base::FlushFile(output_fd.get());

  return 0;
}

}  // namespace
}  // namespace protoprofile
}  // namespace perfetto

int main(int argc, const char** argv) {
  return perfetto::protoprofile::Main(argc, argv);
}
