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

#include "perfetto/tracing/track_event_annotation.h"

namespace perfetto {

TrackEventAnnotation::TrackEventAnnotation() {
  // TODO: Get a trace writer.
}

TrackEventAnnotation::~TrackEventAnnotation() {}

// Dictionary operations.
void TrackEventAnnotation::BeginDictionary(const char* name) {
  PushMode(Mode::DICTIONARY);
}

void TrackEventAnnotation::SetInteger(const char* name, int value) {}
void TrackEventAnnotation::SetDouble(const char* name, double value) {}
void TrackEventAnnotation::SetBoolean(const char* name, bool value) {}
void TrackEventAnnotation::SetString(const char* name, const char* value) {}
void TrackEventAnnotation::SetString(const char* name,
                                     const std::string& value) {}
void TrackEventAnnotation::SetValue(const char* name,
                                    const TrackEventAnnotation& value) {}

void TrackEventAnnotation::EndDictionary() {
  PopMode();
}

// Array operations.
void TrackEventAnnotation::BeginArray(const char* name) {
  PushMode(Mode::ARRAY);
}

void TrackEventAnnotation::AppendInteger(int) {}
void TrackEventAnnotation::AppendDouble(double) {}
void TrackEventAnnotation::AppendBoolean(bool) {}
void TrackEventAnnotation::AppendString(const char*) {}
void TrackEventAnnotation::AppendString(std::string&) {}

void TrackEventAnnotation::EndArray() {
  PopMode();
}

#if PERFETTO_DCHECK_IS_ON()
void TrackEventAnnotation::PushMode(Mode mode) {
  mode_stack_.push_back(mode);
}

void TrackEventAnnotation::PopMode() {
  mode_stack_.pop_back();
}

void TrackEventAnnotation::CheckMode(Mode mode) {
  PERFETTO_DCHECK(mode_stack_.back() == mode);
}
#else   // PERFETTO_DCHECK_IS_ON()
void TrackEventAnnotation::PushMode(Mode) {}
void TrackEventAnnotation::PopMode() {}
void TrackEventAnnotation::CheckMode(Mode) {}
#endif  // PERFETTO_DCHECK_IS_ON()

}  // namespace perfetto
