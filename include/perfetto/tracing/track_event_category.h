/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CATEGORY_H_
#define INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CATEGORY_H_

namespace perfetto {
namespace internal {

struct TrackEventCategory {
  constexpr TrackEventCategory(const char* n) : name(n) {}

  // TODO(skyostil): Make nicer with C++14.
  static constexpr bool StringEq(const char* a, const char* b) {
    return *a != *b ? false
                    : (!*a || !*b) ? (*a == *b) : StringEq(a + 1, b + 1);
  }

  static constexpr size_t Find(const TrackEventCategory* categories,
                               size_t category_count,
                               const char* name,
                               size_t index = 0) {
    return (index == category_count)
               ? category_count
               : StringEq(categories[index].name, name)
                     ? index
                     : Find(categories, category_count, name, index + 1);
  }

  const char* const name;
};

}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CATEGORY_H_
