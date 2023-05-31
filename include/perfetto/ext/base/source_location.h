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

#ifndef INCLUDE_PERFETTO_EXT_BASE_SOURCE_LOCATION_H_
#define INCLUDE_PERFETTO_EXT_BASE_SOURCE_LOCATION_H_

#include <stdint.h>
#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

#include "perfetto/base/logging.h"

namespace perfetto {
namespace base {

// Indicates a location of a character in some source code.
//
// The main purpose of this class is to have an ergonomic way to pass around
// human-readable offsets inside strings for printing in error messages.
struct SourceLocation {
  SourceLocation(std::string _file_name, size_t _line, size_t _column)
      : file_name(std::move(_file_name)), line(_line), column(_column) {}

  // An opaque file name that this SourceLocation points into. This does not
  // have to be a "real" file name (or path) on the filesystem. It's instead
  // intended as an identifier which allows users to uniquely enough identify
  // the source file.
  std::string file_name;

  // The line in the source code for this SourceLocation. Line numbers are
  // 1-indexed (*not* 0-indexed) to correspond to standard behaviour of text
  // editors.
  size_t line;

  // The column in the source code for this SourceLocation. As with line
  // numbers, column numbers are also 1-indexed.
  size_t column;

  bool operator==(const SourceLocation& other) const {
    return file_name == other.file_name && line == other.line &&
           column == other.column;
  }

  // Constructs a SourceLocation object from a source code string and the
  // character offset the SourceLocation should point to in the string.
  static SourceLocation FromSourceAndOffset(std::string_view source,
                                            size_t offset,
                                            std::string file_name) {
    PERFETTO_DCHECK(offset < source.size());
    size_t nl_count = static_cast<size_t>(
        std::count(source.begin(), source.begin() + offset, '\n'));
    size_t prev_nl_offset =
        offset == 0 ? std::string_view::npos : source.rfind('\n', offset - 1);
    size_t column = prev_nl_offset == std::string_view::npos
                        ? offset + 1
                        : offset - prev_nl_offset;
    return SourceLocation{std::move(file_name), nl_count + 1, column};
  }

  // "Rebases" the current SourceLocation to be relative to another
  // SourceLocation. The purporse of this function is to map SourceLocations
  // inside substrings of the source code back to a SourceLocation in the
  // original SourceCode.
  //
  // Suppose for example, we had the following SQL source code
  // ```
  // SELECT * FROM slice;
  //   SELECT *
  //   FROM counter;
  // ```
  // Then, suppose we had a substring of just the second statement. The start of
  // the substring would be |sstr_start| == SourceLocation{2, 3}. The word
  // "counter" in the substring would be |rel_counter| == SourceLocation{2, 7}.
  // The "*" in the sustring would be |rel_star| == SourceLocation{1, 8}
  //
  // Then:
  // |rel_star.RelativeTo(sstr_start)|    == SourceLocation{2, 10}.
  // |rel_counter.RelativeTo(sstr_start)| == SourceLocation{3, 7}.
  // |rel_counter.RelativeTo(rel_star)|   == SourceLocation{2, 7}.
  //
  // NOTE: |context.file_name| MUST equal |file_name|: it is undefined behaviour
  //       if this is not the case.
  SourceLocation RelativeTo(const SourceLocation& context) const {
    PERFETTO_DCHECK(context.file_name == file_name);
    size_t new_line = context.line - 1 + line;
    size_t new_column = line == 1 ? context.column - 1 + column : column;
    return SourceLocation{file_name, new_line, new_column};
  }
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_SOURCE_LOCATION_H_
