/*
 * Copyright (C) 2017 The Android Open Source Project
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

#include <unistd.h>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <utility>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/getopt.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/tools/dummyperf/session.h"

namespace {
void PrintUsage(const char* prog_name) {
  fprintf(stderr, R"(
Usage: %s [option] ...
Options and arguments
    --help : Print this message and exit.
    --version : print the version number and exit.

Example:
    %s 
)",
          prog_name, prog_name);
}

struct Options {
  std::optional<uint32_t> tid;
  std::optional<uint32_t> cpu;
  std::optional<std::string> output;
};

Options ParseCommandLine(int argc, char** argv) {
  static const option long_options[] = {
      {"help", no_argument, nullptr, 'h'},
      {"version", no_argument, nullptr, 'v'},
      {"tid", required_argument, nullptr, 't'},
      {"cpu", required_argument, nullptr, 'c'},
      {"output", required_argument, nullptr, 'o'},
      {"debug", no_argument, nullptr, 'd'},
      {nullptr, 0, nullptr, 0}};

  Options options;

  for (;;) {
    int option = getopt_long(argc, argv, "ht:c:o:", long_options, nullptr);
    if (option == -1)
      break;
    switch (option) {
      case 't': {
        auto tid = perfetto::base::StringToUInt32(optarg);
        if (!tid) {
          fprintf(stderr, "Invalid tid: %s", optarg);
          PrintUsage(argv[0]);
          exit(1);
        }
        options.tid = tid;
        break;
      }

      case 'c': {
        auto cpu = perfetto::base::StringToUInt32(optarg);
        if (!cpu) {
          fprintf(stderr, "Invalid cpu: %s", optarg);
          PrintUsage(argv[0]);
          exit(1);
        }
        options.cpu = cpu;
        break;
      }

      case 'h':
        PrintUsage(argv[0]);
        exit(0);

      case 'o':
        options.output = optarg;
        break;

      default:
        PrintUsage(argv[0]);
        exit(1);
    }
  }
  return options;
}

// void InitTracing() {
//   perfetto::TracingInitArgs args;
//   args.backends = perfetto::kSystemBackend;
//   args.shmem_size_hint_kb = 32 * 1024;
//   args.shmem_page_size_hint_kb = 32;
//   perfetto::Tracing::Initialize(args);
// }

}  // namespace

int main(int argc, char** argv) {
  Options options = ParseCommandLine(argc, argv);

  if (!options.tid) {
    fprintf(stderr, "Tid missing");
    PrintUsage(argv[0]);
    return 1;
  }
  if (options.tid == 0) {
    options.tid = gettid();
  }

  if (!options.cpu) {
    fprintf(stderr, "Cpu missing");
    PrintUsage(argv[0]);
    return 1;
  }

  if (!options.output) {
    fprintf(stderr, "Output missing");
    PrintUsage(argv[0]);
    return 1;
  }

  auto status = perfetto::base::OkStatus();
  auto fd = perfetto::base::OpenFile(*options.output,
                                     O_RDWR | O_CREAT | O_TRUNC, 0600);
  if (!fd) {
    status = perfetto::base::ErrnoStatus("open");
  }

  *options.output += ".raw";
  auto raw_fd = perfetto::base::OpenFile(*options.output,
                                         O_RDWR | O_CREAT | O_TRUNC, 0600);
  if (!raw_fd) {
    status = perfetto::base::ErrnoStatus("open");
  }

  if (status.ok()) {
    status = perfetto::perf::Session::CollectSpe(
        *options.tid, *options.cpu, std::move(fd), std::move(raw_fd));
  }

  if (!status.ok()) {
    fprintf(stderr, "Error: %s\n", status.c_message());
    return 1;
  }
  return 0;
}
