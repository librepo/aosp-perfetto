/*
* Copyright 2023 The Android Open Source Project
*
* Licensed under the Apache License, Version 2.0 (the "License");
* you may not use this file except in compliance with the License.
* You may obtain a copy of the License at
*
*     https://www.apache.org/licenses/LICENSE-2.0
*
* Unless required by applicable law or agreed to in writing, software
* distributed under the License is distributed on an "AS IS" BASIS,
* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
* See the License for the specific language governing permissions and
* limitations under the License.
*/

#include <sys/stat.h>
#include <fstream>
#include <map>
#include <memory>
#include <regex>
#include <set>
#include <sstream>
#include <string>

#include "perfetto/ext/base/getopt.h"
#include "src/trace_processor/sqlite/sqlite_tokenizer.h"

namespace {

} // namespace

int main(int argc, char** argv) {

   static option long_options[] = {
    {"input_dir", required_argument, nullptr, 'i'},
      {"check_only", no_argument, nullptr, 'c'},
      {nullptr, 0, nullptr, 0}};
  int c;

  std::string input_dir;
  bool update_sql_files = false;
  while ((c = getopt_long(argc, argv, "", long_options, nullptr)) != -1) {
    switch (c) {
      case 'i':
        input_dir = optarg;
        break;
      case 'c':
        update_sql_files = true;
        break;
      default: {
        return 1;
      }
    }
  }
  // 4perfetto::trace_processor::SqliteTokenizer* sqlite_token = new perfetto::trace_processor::SqliteTokenizer();
  if(input_dir == "abc" && update_sql_files)
    return 1;
  return 0;
}
