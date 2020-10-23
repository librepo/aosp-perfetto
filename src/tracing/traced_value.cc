// Copyright 2020 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "perfetto/tracing/traced_value.h"

#include "perfetto/base/logging.h"
#include "perfetto/tracing/debug_annotation.h"
#include "protos/perfetto/trace/track_event/debug_annotation.pbzero.h"

namespace perfetto {

// static
TracedValueWriter TracedValueWriter::CreateForTest(
    protos::pbzero::DebugAnnotation* context) {
  return TracedValueWriter(context);
}

void TracedValueWriter::WriteInteger(int64_t value) && {
  if (nested_context_) {
    nested_context_->set_int_value(value);
  } else {
    root_context_->set_int_value(value);
  }
}

void TracedValueWriter::WriteUnsignedInteger(uint64_t value) && {
  if (nested_context_) {
    nested_context_->set_int_value(static_cast<int64_t>(value));
  } else {
    root_context_->set_uint_value(value);
  }
}

void TracedValueWriter::WriteDouble(double value) && {
  if (nested_context_) {
    nested_context_->set_double_value(value);
  } else {
    root_context_->set_double_value(value);
  }
}

void TracedValueWriter::WriteBoolean(bool value) && {
  if (nested_context_) {
    nested_context_->set_bool_value(value);
  } else {
    root_context_->set_bool_value(value);
  }
}

void TracedValueWriter::WriteString(const char* value) && {
  if (nested_context_) {
    nested_context_->set_string_value(value);
  } else {
    root_context_->set_string_value(value);
  }
}

void TracedValueWriter::WriteString(const std::string& value) && {
  if (nested_context_) {
    nested_context_->set_string_value(value);
  } else {
    root_context_->set_string_value(value);
  }
}

void TracedValueWriter::WritePointer(const void* value) && {
  if (nested_context_) {
    nested_context_->set_int_value(reinterpret_cast<int64_t>(value));
  } else {
    root_context_->set_uint_value(reinterpret_cast<uint64_t>(value));
  }
}

TracedValueWriter::DictionaryScope TracedValueWriter::WriteDictionary() && {
  // Note: this passes |is_active_| bit to the parent to be picked
  // later by the new DictionaryScope.

  if (nested_context_) {
    PERFETTO_DCHECK(!nested_context_->is_finalized());
    nested_context_->set_nested_type(
        protos::pbzero::DebugAnnotation_NestedValue_NestedType_DICT);
    return DictionaryScope(nested_context_);
  } else {
    PERFETTO_DCHECK(!root_context_->is_finalized());
    protos::pbzero::DebugAnnotation::NestedValue* value =
        root_context_->set_nested_value();
    value->set_nested_type(
        protos::pbzero::DebugAnnotation_NestedValue_NestedType_DICT);
    return DictionaryScope(value);
  }
}

TracedValueWriter::ArrayScope TracedValueWriter::WriteArray() && {
  // Note: this passes |is_active_| bit to the parent to be picked
  // later by the new ArrayScope.

  if (nested_context_) {
    PERFETTO_DCHECK(!nested_context_->is_finalized());
    nested_context_->set_nested_type(
        protos::pbzero::DebugAnnotation_NestedValue_NestedType_ARRAY);
    return ArrayScope(nested_context_);
  } else {
    PERFETTO_DCHECK(!root_context_->is_finalized());
    protos::pbzero::DebugAnnotation::NestedValue* value =
        root_context_->set_nested_value();
    value->set_nested_type(
        protos::pbzero::DebugAnnotation_NestedValue_NestedType_ARRAY);
    return ArrayScope(value);
  }
}

TracedValueWriter TracedValueWriter::ArrayScope::AppendItem() {
  return TracedValueWriter(value_->add_array_values());
}

TracedValueWriter::DictionaryScope
TracedValueWriter::ArrayScope::AppendDictionary() {
  return AppendItem().WriteDictionary();
}

TracedValueWriter::ArrayScope TracedValueWriter::ArrayScope::AppendArray() {
  return AppendItem().WriteArray();
}

TracedValueWriter TracedValueWriter::DictionaryScope::AddItem(const char* key) {
  value_->add_dict_keys(key);
  return TracedValueWriter(value_->add_dict_values());
}

TracedValueWriter::DictionaryScope
TracedValueWriter::DictionaryScope::AddDictionary(const char* key) {
  return AddItem(key).WriteDictionary();
}

TracedValueWriter::ArrayScope TracedValueWriter::DictionaryScope::AddArray(
    const char* key) {
  return AddItem(key).WriteArray();
}

}  // namespace perfetto
