/*
 * Copyright (C) 2018 The Android Open Source Project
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

#ifndef SRC_PERFETTO_CMD_CMDLINE_PARSER_H_
#define SRC_PERFETTO_CMD_CMDLINE_PARSER_H_

#include <stdint.h>

#include <memory>
#include <string>

#include <optional>


namespace perfetto {

// Cmdline parser for perfetto_cmd.
class CmdlineParser{
 public:
  CmdlineParser(int argc, char** argv);

};

}  // namespace perfetto

#endif  // SRC_PERFETTO_CMD_CMDLINE_PARSER_H_
