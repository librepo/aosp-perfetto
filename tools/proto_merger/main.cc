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

#include <stdio.h>
#include <string>

#include <google/protobuf/compiler/importer.h>
#include <google/protobuf/io/zero_copy_stream_impl.h>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/getopt.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/version.h"
#include "tools/proto_merger/allowlist.h"
#include "tools/proto_merger/proto_file.h"
#include "tools/proto_merger/proto_merger.h"
#include "tools/proto_merger/proto_serializer.h"

namespace perfetto {
namespace proto_merger {
namespace {

class ErrorPrinter : public google::protobuf::io::ErrorCollector {
  void AddError(int line, int col, const std::string& msg) override {
    PERFETTO_ELOG("%d:%d: %s", line, col, msg.c_str());
  }

  void AddWarning(int line, int col, const std::string& msg) override {
    PERFETTO_ILOG("%d:%d: %s", line, col, msg.c_str());
  }
};

std::string BaseName(std::string path) {
  std::replace(path.begin(), path.end(), '\\', '/');
  auto slash_idx = path.rfind('/');
  return slash_idx == std::string::npos ? path : path.substr(slash_idx + 1);
}

const google::protobuf::FileDescriptor* ImportIntoPool(
    const std::string& file,
    google::protobuf::DescriptorPool* pool) {
  base::ScopedFile input_file(base::OpenFile(file, O_RDONLY));
  if (input_file.get() == -1)
    return nullptr;

  google::protobuf::io::FileInputStream stream(input_file.get());
  ErrorPrinter printer;
  google::protobuf::io::Tokenizer tokenizer(&stream, &printer);

  google::protobuf::FileDescriptorProto file_desc;
  google::protobuf::compiler::Parser parser;
  parser.Parse(&tokenizer, &file_desc);

  std::string s = BaseName(file);
  if (s == "descriptor.proto") {
    s = "google/protobuf/descriptor.proto";
  }
  file_desc.set_name(s);
  return pool->BuildFile(file_desc);
}

const char kUsage[] =
    R"(Usage: proto_merger
              [-s source of truth]
              [-i input proto]
              [-a list of fields]
              [-r root message]
              [-o output proto]
)";

int Main(int argc, char** argv) {
  static const option long_options[] = {
      {"help", no_argument, nullptr, 'h'},
      {"version", no_argument, nullptr, 'v'},
      {"sot", required_argument, nullptr, 's'},
      {"input", required_argument, nullptr, 'i'},
      {"allowlist", required_argument, nullptr, 'a'},
      {"root-message", required_argument, nullptr, 'r'},
      {"output", required_argument, nullptr, 'o'},
      {"input-imports", required_argument, nullptr, 'm'},
      {nullptr, 0, nullptr, 0}};

  std::string sot;
  std::string input;
  std::string allowlist;
  std::string root_message;
  std::string output;
  std::vector<std::string> input_imports;

  for (;;) {
    int option =
        getopt_long(argc, argv, "hvds:i:a:r:o:m:", long_options, nullptr);

    if (option == -1)
      break;  // EOF.

    if (option == 'v') {
      printf("%s\n", base::GetVersionString());
      return 0;
    }

    if (option == 's') {
      sot = optarg;
      continue;
    }

    if (option == 'i') {
      input = optarg;
      continue;
    }

    if (option == 'a') {
      allowlist = optarg;
      continue;
    }

    if (option == 'r') {
      root_message = optarg;
      continue;
    }

    if (option == 'o') {
      output = optarg;
      continue;
    }

    if (option == 'm') {
      input_imports.push_back(optarg);
      continue;
    }

    if (option == 'h') {
      fprintf(stdout, kUsage);
      return 0;
    }

    fprintf(stderr, kUsage);
    return 1;
  }

  if (input.empty()) {
    PERFETTO_ELOG("Input empty");
    return 1;
  }

  if (output.empty()) {
    PERFETTO_ELOG("Output empty");
    return 1;
  }

  if (!allowlist.empty() && root_message.empty()) {
    PERFETTO_ELOG("Need to specifiy root message when passing allowlist");
    return 1;
  }

  std::unique_ptr<google::protobuf::DescriptorPool> input_pool(
      new google::protobuf::DescriptorPool());
  for (const std::string& imp : input_imports) {
    ImportIntoPool(imp, input_pool.get());
  }

  auto* input_desc = ImportIntoPool(input, input_pool.get());
  ProtoFile input_file = ProtoFileFromDescriptor(*input_desc);

  ProtoFile merged;
  if (sot.empty()) {
    merged = input_file;
  } else {
    std::unique_ptr<google::protobuf::DescriptorPool> sot_pool(
        new google::protobuf::DescriptorPool());
    auto* sot_desc = ImportIntoPool(sot, sot_pool.get());
    ProtoFile sot_file = ProtoFileFromDescriptor(*sot_desc);

    Allowlist allowed;
    if (!allowlist.empty()) {
      std::string allowlist_contents;
      if (!base::ReadFile(allowlist, &allowlist_contents)) {
        PERFETTO_ELOG("Failed to read allowlist");
        return 1;
      }

      auto* desc = sot_pool->FindMessageTypeByName(root_message);
      if (!desc) {
        PERFETTO_ELOG(
            "Failed to find root message descriptor in SOT proto file");
        return 1;
      }

      auto field_list = base::SplitString(allowlist_contents, "\n");
      base::Status status = AllowlistFromFieldList(*desc, field_list, allowed);
      if (!status.ok()) {
        PERFETTO_ELOG("Failed creating allowlist: %s", status.c_message());
        return 1;
      }
    }

    base::Status status =
        MergeProtoFiles(input_file, sot_file, allowed, merged);
    if (!status.ok()) {
      PERFETTO_ELOG("Failed merging protos: %s", status.c_message());
      return 1;
    }
  }

  base::ScopedFile output_file(
      base::OpenFile(output, O_CREAT | O_WRONLY | O_TRUNC, 0664));
  if (!output_file) {
    PERFETTO_ELOG("%s", output.c_str());
    return 1;
  }
  std::string out = SerializeProtoFile(merged);
  base::WriteAll(*output_file, out.c_str(), out.size());

  return 0;
}

}  // namespace
}  // namespace proto_merger
}  // namespace perfetto

int main(int argc, char** argv) {
  return perfetto::proto_merger::Main(argc, argv);
}
