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

#include <stdio.h>
#include <unistd.h>
#include <cstddef>
#include <cstdint>
#include <string>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/getopt.h"
#include "perfetto/ext/base/version.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/trace_processor.h"
#include "src/trace_processor/rpc/rpc.h"

namespace perfetto {
namespace trace_processor {
namespace {

void PrintUsage(char** argv) {
  PERFETTO_ELOG(R"(
Trace Processor RPC Shell.
Usage: %s [FLAGS]

Options:
 -h, --help                           Prints this guide.
 -v, --version                        Prints the version of trace processor.)",
                argv[0]);
}

void ParseCommandLineOptions(int argc, char** argv) {
  static const option long_options[] = {
      {"help", no_argument, nullptr, 'h'},
      {"version", no_argument, nullptr, 'v'},
      {nullptr, 0, nullptr, 0},
  };

  for (;;) {
    int option = getopt_long(argc, argv, "hv", long_options, nullptr);

    if (option == -1)
      break;  // EOF.

    if (option == 'v') {
      printf("%s\n", base::GetVersionString());
      exit(0);
    }

    PrintUsage(argv);
    exit(option == 'h' ? 0 : 1);
  }
}

bool g_did_write_fail = false;

base::Status RpcMain(int argc, char** argv) {
  ParseCommandLineOptions(argc, argv);

  Config config;
  config.ingest_ftrace_in_raw_table = false;

  Rpc rpc(TraceProcessor::CreateInstance(config));
  std::string buffer(4096, '\0');
  for (;;) {
    ssize_t ret = base::Read(STDIN_FILENO, buffer.data(), buffer.size());
    if (ret == -1) {
      return base::ErrStatus("Failed while reading the buffer");
    }
    if (ret == 0) {
      break;
    }
    rpc.SetRpcResponseFunction([](const void* ptr, uint32_t size) {
      if (g_did_write_fail) {
        return;
      }
      ssize_t ret = base::WriteAll(STDOUT_FILENO, ptr, size);
      if (ret < 0 || static_cast<uint32_t>(ret) != size) {
        g_did_write_fail = true;
      }
    });
    rpc.OnRpcRequest(buffer.data(), static_cast<size_t>(ret));
    rpc.SetRpcResponseFunction(nullptr);
    if (g_did_write_fail) {
      return base::ErrStatus("Failed while writing to response file");
    }
  }
  return base::OkStatus();
}

}  // namespace

}  // namespace trace_processor
}  // namespace perfetto

int main(int argc, char** argv) {
  auto status = perfetto::trace_processor::RpcMain(argc, argv);
  if (!status.ok()) {
    fprintf(stderr, "%s\n", status.c_message());
    return 1;
  }
  return 0;
}
