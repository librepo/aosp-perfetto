// Copyright 2020 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "perfetto/tracing/output_context.h"

#include "perfetto/base/logging.h"
#include "perfetto/tracing/debug_annotation.h"
#include "protos/perfetto/trace/track_event/debug_annotation.pbzero.h"

namespace perfetto {

// static
OutputContext OutputContext::CreateForTest(
    protos::pbzero::DebugAnnotation* context) {
  return OutputContext(context);
}

OutputContext::OutputContext(
    perfetto::protos::pbzero::DebugAnnotation* root_context)
    : root_context_(root_context) {}

OutputContext::OutputContext(
    perfetto::protos::pbzero::DebugAnnotation::NestedValue* nested_context)
    : nested_context_(nested_context) {}

void OutputContext::WriteInteger(int64_t value) && {
  if (nested_context_) {
    nested_context_->set_int_value(value);
  } else {
    root_context_->set_int_value(value);
  }
}

void OutputContext::WriteUnsignedInteger(uint64_t value) && {
  if (nested_context_) {
    nested_context_->set_int_value(static_cast<int64_t>(value));
  } else {
    root_context_->set_uint_value(value);
  }
}

void OutputContext::WriteDouble(double value) && {
  if (nested_context_) {
    nested_context_->set_double_value(value);
  } else {
    root_context_->set_double_value(value);
  }
}
void OutputContext::WriteBoolean(bool value) && {
  if (nested_context_) {
    nested_context_->set_bool_value(value);
  } else {
    root_context_->set_bool_value(value);
  }
}

void OutputContext::WriteString(const char* value) && {
  if (nested_context_) {
    nested_context_->set_string_value(value);
  } else {
    root_context_->set_string_value(value);
  }
}

void OutputContext::WriteString(const std::string& value) && {
  if (nested_context_) {
    nested_context_->set_string_value(value);
  } else {
    root_context_->set_string_value(value);
  }
}

void OutputContext::WritePointer(const void* value) && {
  if (nested_context_) {
    nested_context_->set_int_value(reinterpret_cast<int64_t>(value));
  } else {
    root_context_->set_uint_value(reinterpret_cast<uint64_t>(value));
  }
}

OutputContext::DictionaryScope OutputContext::WriteDictionary() && {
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

OutputContext::ArrayScope OutputContext::WriteArray() && {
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

OutputContext::ArrayScope::ArrayScope(
    protos::pbzero::DebugAnnotation::NestedValue* value)
    : value_(value) {}

OutputContext::ArrayScope::~ArrayScope() {}

OutputContext OutputContext::ArrayScope::AppendItem() {
  return OutputContext(value_->add_array_values());
}

OutputContext::DictionaryScope OutputContext::ArrayScope::AppendDictionary() {
  return AppendItem().WriteDictionary();
}

OutputContext::ArrayScope OutputContext::ArrayScope::AppendArray() {
  return AppendItem().WriteArray();
}

OutputContext::DictionaryScope::DictionaryScope(
    protos::pbzero::DebugAnnotation::NestedValue* value)
    : value_(value) {}

OutputContext::DictionaryScope::~DictionaryScope() {}

OutputContext OutputContext::DictionaryScope::AddItem(const char* key) {
  value_->add_dict_keys(key);
  return OutputContext(value_->add_dict_values());
}

OutputContext::DictionaryScope OutputContext::DictionaryScope::AddDictionary(
    const char* key) {
  return AddItem(key).WriteDictionary();
}

OutputContext::ArrayScope OutputContext::DictionaryScope::AddArray(
    const char* key) {
  return AddItem(key).WriteArray();
}

}  // namespace perfetto
