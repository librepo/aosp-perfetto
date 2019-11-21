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
  auto value = annotation_->set_nested_value();
  value->set_nested_type(
      protos::pbzero::DebugAnnotation_NestedValue_NestedType_DICT);
  stack_.emplace_back(Node {
    value,
#if PERFETTO_DCHECK_IS_ON()
        Node::Type::DICTIONARY
#endif
  });
}

TrackEventAnnotation::~TrackEventAnnotation() {
  PopNode();
  CheckNode(Node::Type::DICTIONARY);
  PERFETTO_DCHECK(stack_.empty());
}

void TrackEventAnnotation::BeginDictionary(const char* name) {
  CheckNode(Node::Type::DICTIONARY);
  CurrentValue()->add_dict_keys(name);

  auto value = CurrentValue()->add_dict_values();
  value->set_nested_type(
      protos::pbzero::DebugAnnotation_NestedValue_NestedType_DICT);
  stack_.emplace_back(Node {
    value,
#if PERFETTO_DCHECK_IS_ON()
        Node::Type::DICTIONARY
#endif
  });
}

void TrackEventAnnotation::SetInteger(const char* name, int number) {
  CheckNode(Node::Type::DICTIONARY);
  CurrentValue()->add_dict_keys(name);
  auto value = CurrentValue()->add_dict_values();
  value->set_int_value(number);
}

void TrackEventAnnotation::SetDouble(const char* name, double number) {
  CheckNode(Node::Type::DICTIONARY);
  CurrentValue()->add_dict_keys(name);
  auto value = CurrentValue()->add_dict_values();
  value->set_double_value(number);
}

void TrackEventAnnotation::SetBoolean(const char* name, bool boolean) {
  CheckNode(Node::Type::DICTIONARY);
  CurrentValue()->add_dict_keys(name);
  auto value = CurrentValue()->add_dict_values();
  value->set_bool_value(boolean);
}

void TrackEventAnnotation::SetString(const char* name, const char* string) {
  CheckNode(Node::Type::DICTIONARY);
  CurrentValue()->add_dict_keys(name);
  auto value = CurrentValue()->add_dict_values();
  value->set_string_value(string);
}

void TrackEventAnnotation::SetString(const char* name,
                                     const std::string& string) {
  CheckNode(Node::Type::DICTIONARY);
  CurrentValue()->add_dict_keys(name);
  auto value = CurrentValue()->add_dict_values();
  value->set_string_value(string);
}

void TrackEventAnnotation::SetValue(const char* name,
                                    const TrackEventAnnotation&) {
  CheckNode(Node::Type::DICTIONARY);
  CurrentValue()->add_dict_keys(name);
  // TODO
  // auto value = CurrentValue()->add_dict_values();
}

void TrackEventAnnotation::EndDictionary() {
  CheckNode(Node::Type::DICTIONARY);
  PopNode();
}

void TrackEventAnnotation::BeginArray(const char* name) {
  CheckNode(Node::Type::DICTIONARY);
  CurrentValue()->add_dict_keys(name);

  auto value = CurrentValue()->add_dict_values();
  value->set_nested_type(
      protos::pbzero::DebugAnnotation_NestedValue_NestedType_ARRAY);
  stack_.emplace_back(Node {
    value,
#if PERFETTO_DCHECK_IS_ON()
        Node::Type::ARRAY
#endif
  });
}

void TrackEventAnnotation::AppendInteger(int number) {
  CheckNode(Node::Type::ARRAY);
  auto value = CurrentValue()->add_array_values();
  value->set_int_value(number);
}

void TrackEventAnnotation::AppendDouble(double number) {
  CheckNode(Node::Type::ARRAY);
  auto value = CurrentValue()->add_array_values();
  value->set_double_value(number);
}

void TrackEventAnnotation::AppendBoolean(bool boolean) {
  CheckNode(Node::Type::ARRAY);
  auto value = CurrentValue()->add_array_values();
  value->set_bool_value(boolean);
}

void TrackEventAnnotation::AppendString(const char* string) {
  CheckNode(Node::Type::ARRAY);
  auto value = CurrentValue()->add_array_values();
  value->set_string_value(string);
}

void TrackEventAnnotation::AppendString(std::string& string) {
  CheckNode(Node::Type::ARRAY);
  auto value = CurrentValue()->add_array_values();
  value->set_string_value(string);
}

void TrackEventAnnotation::EndArray() {
  CheckNode(Node::Type::ARRAY);
  PopNode();
}

void TrackEventAnnotation::PopNode() {
  stack_.pop_back();
}

void TrackEventAnnotation::CheckNode(Node::Type type) {
#if PERFETTO_DCHECK_IS_ON()
  PERFETTO_DCHECK(stack_.back().type == type);
#endif
}

protos::pbzero::DebugAnnotation::NestedValue*
TrackEventAnnotation::CurrentValue() {
  return stack_.back().value;
}

}  // namespace perfetto
