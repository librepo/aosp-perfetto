/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include "src/perfetto_cmd/cmdline_parser.h"

#include "perfetto/base/logging.h"
#include "src/base/argparser/argparser.h"

namespace perfetto {

CmdlineParser::CmdlineParser(int argc, char** argv) {
  base::ArgParser p;
  auto& arg_background =
      p.Add("--background", 'd')
          .Help(
              "Exits immediately and continues in the background. Prints the "
              "PID of the bg process. The printed PID can used to gracefully "
              "terminate the tracing session by issuing a `kill -TERM "
              "$PRINTED_PID`");

  auto& arg_background_wait =
      p.Add("--background-wait", 'D')
          .Help(
              "Like --background, but waits (up to 30s) for all data sources "
              "to be started before exiting. Exit code is zero if a successful "
              "acknowledgement is received, non-zero otherwise (error or "
              "timeout).");
  p.MutuallyExclusive({arg_background, arg_background_wait});

  auto& arg_clone = p.Add("--clone").NumericArgRequired().Help(
      "TSID",
      "Creates a read-only clone of an existing tracing "
      "session, identified by its ID (see --query).");
  auto& arg_config =
      p.Add("--config", 'c')
          .StringArgRequired()
          .Help("/data/misc/perfetto-configs/x.cfg or - for stdin");

  auto& arg_out =
      p.Add("--out", 'o')
          .StringArgRequired()
          .Help(
              "/data/misc/perfetto-trace/trace.pftrace or - for stdout. If "
              "using CLONE_SNAPSHOT triggers, each snapshot will be saved in a "
              "new file with a counter suffix (e.g., file.0, file.1, file.2).");

  auto& arg_txt = p.Add("--txt")
                      .Requires(arg_config)
                      .Help(
                          "Parse config as pbtxt. Not for production use. Not "
                          "a stable API.");

  auto& arg_query = p.Add("--query").Help(
      "Queries the service state and prints it as human-readable text. --long "
      "allows the output to extend past 80 chars.");

  auto& arg_long = p.Add("--long").Requires(arg_query).Help(
      "Allows extended output on --query");

  auto& light_section = p.AddHelpSection(
      "Light configuration flags: (only when NOT using -c/--config)");

  auto& arg_time = p.Add("--time", 't')
                       .StringArgRequired()
                       .HelpGroup(light_section)
                       .Help("Trace duration N[s,m,h] (default: 10s)");
  auto& arg_buffers= p.Add("--buffer", 'b')
                       .StringArgRequired()
                       .HelpGroup(light_section)
                       .Help("Ring buffer size N[mb,gb] (default: 32mb)");
  auto& arg_size = p.Add("--size", 's')
                       .StringArgRequired()
                       .HelpGroup(light_section)
                       .Help("Max file size N[mb,gb] (default: in-memory ring-buffer only)");
auto& arg_app = p.Add("--app", 'a')
                       .StringArgRequired()
                       .SupportMultiple()
                       .HelpGroup(light_section)
                       .Help("Android (atrace) app name");



  p.Parse(argc, argv);
}

}  // namespace perfetto
