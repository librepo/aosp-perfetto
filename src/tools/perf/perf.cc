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

#include <getopt.h>
#include <cstdio>
#include <fstream>
#include <optional>
#include <string>

#include "perfetto/protozero/field.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace/trace.pbzero.h"
#include "src/tools/perf/perf_file.h"
#include "src/tools/perf/trace_writer.h"

namespace {

using ::perfetto::protos::pbzero::Trace;
using ::perfetto::tools::perf::PerfFile;
using ::perfetto::tools::perf::TraceWriter;
using ::protozero::ConstChars;
using ::protozero::HeapBuffered;

const char kUsage[] =
    R"(usage: perf [-h] [-a] [-d] [-i path] [-o output path] 

    -h, --help      Help
    -a, --append    Generate trace file so it can be appended to an existing one
    -d, --dump      Dump contents of perf data file
    -i, --input     Path to perf data file
    -o, --output    Output path. If not set stdout will be used

)";

void WriteToFile(const std::string& filename, ConstChars data) {
  std::ofstream out(filename, std::ios::binary | std::ios::trunc);
  if (!out.is_open()) {
    fprintf(stderr, "Failed to open file: %s\n", filename.c_str());
    exit(1);
  }
  out.write(data.data, static_cast<std::streamsize>(data.size));
  if (out.fail()) {
    fprintf(stderr, "Failed to write file: %s\n", filename.c_str());
    exit(1);
  }
}

int AppendPerfMain(int argc, char** argv) {
  static option long_options[] = {{"help", no_argument, nullptr, 'h'},
                                  {"append", no_argument, nullptr, 'a'},
                                  {"dump", no_argument, nullptr, 'd'},
                                  {"input", no_argument, nullptr, 'i'},
                                  {"output", no_argument, nullptr, 'o'},
                                  {nullptr, 0, nullptr, 0}};

  std::optional<std::string> output;
  std::optional<std::string> input;
  bool append = false;
  bool dump = false;

  for (;;) {
    int option = getopt_long(argc, argv, "dhao:i:", long_options, nullptr);

    if (option == -1)
      break;  // EOF.

    if (option == 'h') {
      fprintf(stdout, kUsage);
      exit(0);
    }

    if (option == 'd') {
      dump = true;
      continue;
    }

    if (option == 'o') {
      output = optarg;
      continue;
    }

    if (option == 'i') {
      input = optarg;
      continue;
    }

    if (option == 'a') {
      append = true;
      continue;
    }

    fprintf(stderr, kUsage);
    return 1;
  }

  if (optind != argc) {
    fprintf(stderr, "Too many parameters\n");
    fprintf(stderr, kUsage);
    return 1;
  }

  if (!input) {
    fprintf(stderr, "Input path missing\n");
    fprintf(stderr, kUsage);
    return 1;
  }

  const auto file = PerfFile::Open(*input);
  if (!file.ok()) {
    fprintf(stderr, "%s\n", file.status().c_message());
    return 1;
  }

  if (!output) {
    output = "/proc/self/fd/1";
  }

  if (dump) {
    const auto data = file.value()->Dump();
    if (!data.ok()) {
      fprintf(stderr, "%s\n", data.status().c_message());
      return 1;
    }

    WriteToFile(*output, ConstChars{data->data(), data->size()});
    return 0;
  }

  HeapBuffered<Trace> trace;
  TraceWriter writer(file->get(), trace.get());
  writer.set_append_to_trace(append);
  auto status = file->get()->ForEachRecord(writer);
  if (!status.ok()) {
    fprintf(stderr, "%s\n", status.c_message());
    return 1;
  }

  const auto data = trace.SerializeAsString();
  WriteToFile(*output, ConstChars{data.data(), data.size()});

  return 0;
}
}  // namespace

int main(int argc, char** argv) {
  return AppendPerfMain(argc, argv);
}
