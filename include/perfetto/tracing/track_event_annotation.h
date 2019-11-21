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

#ifndef INCLUDE_PERFETTO_TRACING_TRACK_EVENT_ANNOTATION_H_
#define INCLUDE_PERFETTO_TRACING_TRACK_EVENT_ANNOTATION_H_

#include "perfetto/base/export.h"
#include "perfetto/base/logging.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace/track_event/debug_annotation.pbzero.h"

#include <string>
#include <vector>

namespace perfetto {

class PERFETTO_EXPORT TrackEventAnnotation {
 public:
  TrackEventAnnotation();
  ~TrackEventAnnotation();

  // Dictionary operations.
  void BeginDictionary(const char* name);
  void SetInteger(const char* name, int);
  void SetDouble(const char* name, double);
  void SetBoolean(const char* name, bool);
  void SetString(const char* name, const char*);
  void SetString(const char* name, const std::string&);
  void SetValue(const char* name, const TrackEventAnnotation&);
  void EndDictionary();

  // Array operations.
  void BeginArray(const char* name);
  void AppendInteger(int);
  void AppendDouble(double);
  void AppendBoolean(bool);
  void AppendString(const char*);
  void AppendString(std::string&);
  void EndArray();

 private:
  protozero::HeapBuffered<protos::pbzero::DebugAnnotation> annotation_;

  struct Node {
    enum class Type { DICTIONARY, ARRAY };

    protos::pbzero::DebugAnnotation::NestedValue* value;

#if PERFETTO_DCHECK_IS_ON()
    // In debug builds we check the pairings of {Start,End}{Dictionary,Array}.
    Type type;
#endif  // PERFETTO_DCHECK_IS_ON()
  };

  void PopNode();
  void CheckNode(Node::Type);
  protos::pbzero::DebugAnnotation::NestedValue* CurrentValue();

  std::vector<Node> stack_;
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_ANNOTATION_H_
