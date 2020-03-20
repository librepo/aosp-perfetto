/*
 * Copyright (C) 2020 The Android Open Source Project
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

// This is a header-only file because we want to use this in the ART plugin,
// which should not depend on any Perfetto compilation units other than the
// client API.

#ifndef SRC_PROFILING_MEMORY_PARSE_SMAPS_H_
#define SRC_PROFILING_MEMORY_PARSE_SMAPS_H_

#include <string>

#include <errno.h>
#include <unistd.h>

#include <inttypes.h>

namespace perfetto {
namespace profiling {

struct SmapsEntry {
  int64_t size_kb = -1;
  int64_t private_dirty_kb = -1;
  int64_t swap_kb = -1;
  std::string pathname;
};

struct SmapsParserState {
  bool parsed_header = false;
  SmapsEntry current_entry{};
};

template <typename T>
static bool ParseSmaps(int fd, T callback) {
  size_t buf_pos = 0;
  char buf[1024];

  SmapsParserState state;

  for (;;) {
    ssize_t rd = read(fd, buf + buf_pos, sizeof(buf) - buf_pos);
    if (rd == -1) {
      if (errno == EINTR)
        continue;
      return false;
    } else if (rd == 0) {
      if (buf_pos > 0) {
        if (buf_pos == sizeof(buf)) {
          return false;
        }
        buf[buf_pos] = '\0';
        // Read last line with missing EOL.
        if (!ParseSmapsLine(buf, buf_pos, &state, callback)) {
          return false;
        }
      } else {
        if (state.parsed_header)
          callback(state.current_entry);
      }
      return true;
    } else {  // rd > 0
      size_t new_buf_pos = buf_pos + static_cast<size_t>(rd);
      for (size_t i = buf_pos; i < new_buf_pos; ++i) {
        if (buf[i] == '\n') {
          buf[i] = '\0';

          if (!ParseSmapsLine(buf, i, &state, callback)) {
            return false;
          }
          new_buf_pos -= i + 1;
          memmove(buf, buf + i + 1, new_buf_pos);
          i = 0;
        }
      }
      buf_pos = new_buf_pos;
      if (buf_pos == sizeof(buf)) {
        errno = EOVERFLOW;
        return false;
      }
    }
  }
  return true;
}

static ssize_t FindNthhToken(char* line, size_t n, size_t size) {
  size_t tokens = 0;
  bool parsing_token = false;
  for (size_t i = 0; i < size; ++i) {
    if (!parsing_token && line[i] != ' ') {
      parsing_token = true;
      if (tokens++ == n)
        return static_cast<ssize_t>(i - 1);
    }
    if (line[i] == ' ')
      parsing_token = false;
  }
  return -1;
}

template <typename T>
static bool ParseSmapsLine(char* line,
                           size_t size,
                           SmapsParserState* state,
                           T callback) {
  void* first_token_end = memchr(line, ' ', size);
  if (first_token_end == nullptr)
    return false;  // Malformed.
  size_t first_token_size = reinterpret_cast<uintptr_t>(first_token_end) -
                            reinterpret_cast<uintptr_t>(line);

  bool is_header = memchr(line, ':', first_token_size) == nullptr;

  if (is_header) {
    if (state->parsed_header)
      callback(state->current_entry);

    state->current_entry = {};
    ssize_t last_token_begin = FindNthhToken(line, 5u, size);
    if (last_token_begin != -1) {
      state->current_entry.pathname.assign(
          line + last_token_begin + 1,
          size - (static_cast<size_t>(last_token_begin) + 1));
    }
    state->parsed_header = true;
    return true;
  }
  if (!state->parsed_header)
    return false;

  sscanf(line, "Size: %" PRId64 " kB", &state->current_entry.size_kb);
  sscanf(line, "Swap: %" PRId64 " kB", &state->current_entry.swap_kb);
  sscanf(line, "Private_Dirty: %" PRId64 " kB",
         &state->current_entry.private_dirty_kb);
  return true;
}

}  // namespace profiling
}  // namespace perfetto

#endif  // SRC_PROFILING_MEMORY_PARSE_SMAPS_H_
