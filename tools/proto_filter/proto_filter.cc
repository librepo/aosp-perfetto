/*
 * Copyright (C) 2021 The Android Open Source Project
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
#include <list>
#include <map>
#include <memory>
#include <set>

#include <google/protobuf/compiler/importer.h>
#include <google/protobuf/dynamic_message.h>
#include <google/protobuf/io/zero_copy_stream_impl.h>

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/getopt.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/version.h"
#include "perfetto/protozero/field.h"
#include "perfetto/protozero/packed_repeated_fields.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/proto_utils.h"
#include "perfetto/protozero/scattered_heap_buffer.h"

#include "src/protozero/filtering/proto_filter.pbzero.h"

namespace perfetto {
namespace proto_filter {
namespace {

class MultiFileErrorCollectorImpl
    : public google::protobuf::compiler::MultiFileErrorCollector {
 public:
  ~MultiFileErrorCollectorImpl() override;
  void AddError(const std::string&, int, int, const std::string&) override;
  void AddWarning(const std::string&, int, int, const std::string&) override;
};

MultiFileErrorCollectorImpl::~MultiFileErrorCollectorImpl() = default;

void MultiFileErrorCollectorImpl::AddError(const std::string& filename,
                                           int line,
                                           int column,
                                           const std::string& message) {
  PERFETTO_ELOG("Error %s %d:%d: %s", filename.c_str(), line, column,
                message.c_str());
}

void MultiFileErrorCollectorImpl::AddWarning(const std::string& filename,
                                             int line,
                                             int column,
                                             const std::string& message) {
  PERFETTO_ELOG("Warning %s %d:%d: %s", filename.c_str(), line, column,
                message.c_str());
}

class Generator {
 public:
  struct Message {
    struct Field {
      std::string name;
      std::string type;                // "uint32", "string", "message"
      Message* nested_type = nullptr;  // Only when type == "message".
      bool is_simple() const { return nested_type == nullptr; }
    };
    std::string full_name;  // e.g., "perfetto.protos.Foo.Bar";
    std::map<uint32_t /*field_id*/, Field> fields;

    // True if at least one field has a non-null |nestd_type|.
    bool has_nested_fields = false;
  };

  Message* ProcessMessageDescriptor(const google::protobuf::Descriptor* root);
  void Dedupe();
  void PrintAsText();
  std::string Serialize();

 private:
  // list<> because pointers need to be stable.
  std::list<Message> descriptors_;
  std::map<std::string, Message*> descriptors_by_full_name_;
};

// Generates a Message object for the given libprotobuf message descriptor.
// Recurses as needed into nested fields.
Generator::Message* Generator::ProcessMessageDescriptor(
    const google::protobuf::Descriptor* proto) {
  auto descr_it = descriptors_by_full_name_.find(proto->full_name());
  if (descr_it != descriptors_by_full_name_.end())
    return descr_it->second;

  descriptors_.emplace_back();
  Message* msg = &descriptors_.back();
  msg->full_name = proto->full_name();
  descriptors_by_full_name_[msg->full_name] = msg;
  for (int i = 0; i < proto->field_count(); ++i) {
    const auto* proto_field = proto->field(i);
    const uint32_t field_id = static_cast<uint32_t>(proto_field->number());
    PERFETTO_CHECK(msg->fields.count(field_id) == 0);
    auto& field = msg->fields[field_id];
    field.name = proto_field->name();
    field.type = proto_field->type_name();
    if (proto_field->message_type()) {
      msg->has_nested_fields = true;
      // Recurse.
      field.nested_type = ProcessMessageDescriptor(proto_field->message_type());
    }
  }
  return msg;
}

// Deduplicates leaf messages having the same sets of field ids.
void Generator::Dedupe() {
  std::map<std::string /*identity*/, Message*> index;

  std::map<Message*, Message*> dupe_graph;  // K,V: K shall be duped against V.

  // As a first pass, generate an |identity| string for each leaf message. The
  // identity is simply the comma-separated stringification of its field ids.
  // If another message with the same identity exists, add an edge to the graph.
  const size_t initial_count = descriptors_.size();
  size_t field_count = 0;
  for (auto& descr : descriptors_) {
    if (descr.has_nested_fields)
      continue;  // Dedupe only leaf messages without nested fields.
    std::string identity;
    for (const auto& id_and_field : descr.fields)
      identity.append(std::to_string(id_and_field.first) + ",");
    auto it_and_inserted = index.emplace(identity, &descr);
    if (!it_and_inserted.second) {
      // insertion failed, a dupe exists already.
      Message* dupe_against = it_and_inserted.first->second;
      dupe_graph.emplace(&descr, dupe_against);
    }
  }

  // Now apply de-duplications by re-directing the nested_type pointer to the
  // equivalent descriptors that have the same set of allowed field ids.
  std::set<Message*> referenced_descriptors;
  referenced_descriptors.emplace(&descriptors_.front());  // The root.
  for (auto& descr : descriptors_) {
    for (auto& id_and_field : descr.fields) {
      Message* target = id_and_field.second.nested_type;
      if (!target)
        continue;  // Only try to dedupe nested types.
      auto it = dupe_graph.find(target);
      if (it == dupe_graph.end()) {
        referenced_descriptors.emplace(target);
        continue;
      }
      ++field_count;
      // Replace with the dupe.
      id_and_field.second.nested_type = it->second;
    }  // for (nested_fields).
  }    // for (descriptors_).

  // Remove unreferenced descriptors. We should much rather crash in the case of
  // a logic bug rathern than trying to use them but don't emit them.
  size_t removed_count = 0;
  for (auto it = descriptors_.begin(); it != descriptors_.end();) {
    if (referenced_descriptors.count(&*it)) {
      ++it;
    } else {
      ++removed_count;
      it = descriptors_.erase(it);
    }
  }
  PERFETTO_LOG(
      "Deduplication removed %zu duped descriptors out of %zu descriptors from "
      "%zu fields",
      removed_count, initial_count, field_count);
}

// Generate the proto-encoded bytes for the filter.
std::string Generator::Serialize() {
  using ProtoFilter = protozero::pbzero::ProtoFilter;
  protozero::HeapBuffered<protozero::pbzero::ProtoFilter> filter;

  // Assign indexes to descriptors, simply by counting them in order;
  std::map<Message*, uint32_t> descr_to_idx;
  for (auto& descr : descriptors_)
    descr_to_idx[&descr] = static_cast<uint32_t>(descr_to_idx.size());

  protozero::PackedVarInt words;
  for (auto& descr : descriptors_) {
    for (auto it = descr.fields.begin(); it != descr.fields.end();) {
      uint32_t field_id = it->first;
      const Message::Field& field = it->second;
      if (field.nested_type) {
        words.Append(field_id << 3 | ProtoFilter::FILTER_OPCODE_NESTED_FIELD);
        // Append the index of the target submessage.
        PERFETTO_CHECK(descr_to_idx.count(field.nested_type));
        words.Append(descr_to_idx[field.nested_type]);
        ++it;
        continue;
      }
      // Simple field. Lookahead to see if we have a range of contiguous simple
      // fields.
      for (uint32_t range_len = 1;; ++range_len) {
        ++it;
        if (it != descr.fields.end() && it->first == field_id + range_len &&
            it->second.is_simple()) {
          continue;
        }
        // At this point it points to either the end() of the vector or a
        // non-contiguous or non-simple field (which will be picked up by the
        // next iteration).
        if (range_len == 1) {
          words.Append(field_id << 3 | ProtoFilter::FILTER_OPCODE_SIMPLE_FIELD);
        } else {
          words.Append(field_id << 3 |
                       ProtoFilter::FILTER_OPCODE_SIMPLE_FIELD_RANGE);
          words.Append(range_len);
        }
        break;
      }  // for (range_len)
    }    // for (descr.fields)
    words.Append(ProtoFilter::FILTER_OPCODE_END_OF_MESSAGE);
  }  // for (descriptors)
  filter->set_bitstream(words);
  return filter.SerializeAsString();
}

// Prints the list of messages and fields in a diff-friendly text format.
void Generator::PrintAsText() {
  const std::string& root_name = descriptors_.front().full_name;
  std::string root_prefix = root_name.substr(0, root_name.rfind('.'));
  if (!root_prefix.empty())
    root_prefix.append(".");

  for (const auto& descr : descriptors_) {
    for (const auto& id_and_field : descr.fields) {
      const uint32_t field_id = id_and_field.first;
      const auto& field = id_and_field.second;
      const Message* nested_type = id_and_field.second.nested_type;
      auto stripped_name = base::StripPrefix(descr.full_name, root_prefix);
      std::string stripped_nested =
          nested_type ? base::StripPrefix(nested_type->full_name, root_prefix)
                      : "";

      base::StripPrefix(descr.full_name, root_prefix);
      printf("%-60s %3u %-8s %-32s %s\n", stripped_name.c_str(), field_id,
             field.type.c_str(), field.name.c_str(), stripped_nested.c_str());
    }
  }
}

int Main(int argc, char** argv) {
  auto print_usage = [argv] {
    fprintf(
        stderr,
        "Usage: %s -i proto_in [-I proto_path] [-o filter_out] [--dedupe]\n",
        argv[0]);
  };
  static const option long_options[] = {
      {"help", no_argument, nullptr, 'h'},
      {"version", no_argument, nullptr, 'v'},
      {"proto_path", no_argument, nullptr, 'I'},
      {"proto_in", no_argument, nullptr, 'i'},
      {"filter_out", no_argument, nullptr, 'o'},
      {"root_message", no_argument, nullptr, 'r'},
      {"dedupe", no_argument, nullptr, 'd'},
      {nullptr, 0, nullptr, 0}};

  std::string proto_in;
  std::string filter_out;
  std::string proto_path;
  std::string root_message_arg;
  bool dedupe = false;

  for (;;) {
    int option = getopt_long(argc, argv, "hdgvi:o:I:r:", long_options, nullptr);

    if (option == -1)
      break;  // EOF.

    if (option == 'v') {
      printf("%s\n", base::GetVersionString());
      exit(0);
    }

    if (option == 'i') {
      proto_in = optarg;
      continue;
    }

    if (option == 'o') {
      filter_out = optarg;
      continue;
    }

    if (option == 'I') {
      proto_path = optarg;
      continue;
    }

    if (option == 'r') {
      root_message_arg = optarg;
      continue;
    }

    if (option == 'd') {
      dedupe = true;
      continue;
    }

    print_usage();
    exit(option == 'h' ? 0 : 1);
  }

  if (proto_in.empty()) {
    print_usage();
    return 1;
  }

  google::protobuf::compiler::DiskSourceTree dst;
  dst.MapPath("/", "/");
  dst.MapPath("", proto_path);
  MultiFileErrorCollectorImpl mfe;
  google::protobuf::compiler::Importer importer(&dst, &mfe);
  const google::protobuf::FileDescriptor* root_file = importer.Import(proto_in);
  const google::protobuf::Descriptor* root_msg = nullptr;
  if (!root_message_arg.empty()) {
    root_msg = importer.pool()->FindMessageTypeByName(root_message_arg);
  } else if (root_file->message_type_count() > 0) {
    // The user didn't specfy the root type. Pick the first type in the file,
    // most times it's the right guess.
    root_msg = root_file->message_type(0);
    if (root_msg)
      PERFETTO_LOG(
          "The guessed root message name is \"%s\". Pass -r com.MyName to "
          "override",
          root_msg->full_name().c_str());
  }

  if (!root_msg) {
    PERFETTO_ELOG("Could not find the root message \"%s\" in %s",
                  root_message_arg.c_str(), proto_in.c_str());
    return 1;
  }

  base::ScopedFile out_fd;

  if (!filter_out.empty()) {
    out_fd = base::OpenFile(filter_out, O_WRONLY | O_TRUNC | O_CREAT, 0600);
    if (!out_fd) {
      PERFETTO_ELOG("Could not open output path (%s)", filter_out.c_str());
      return 1;
    }
  }

  Generator gen;
  gen.ProcessMessageDescriptor(root_msg);
  if (dedupe)
    gen.Dedupe();

  gen.PrintAsText();

  std::string out_data = gen.Serialize();
  if (out_fd)
    base::WriteAll(*out_fd, out_data.data(), out_data.size());
  return 0;
}

}  // namespace
}  // namespace proto_filter
}  // namespace perfetto

int main(int argc, char** argv) {
  return perfetto::proto_filter::Main(argc, argv);
}
