// Copyright 2020 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "perfetto/tracing/traced_value.h"

#include "perfetto/base/logging.h"
#include "perfetto/tracing/debug_annotation.h"
#include "protos/perfetto/trace/track_event/debug_annotation.pbzero.h"

namespace perfetto {

// static
TracedValue TracedValue::CreateForTest(
    protos::pbzero::DebugAnnotation* context) {
#if !PERFETTO_DCHECK_IS_ON()
  return TracedValue(context);
#else
  return TracedValue(context, nullptr);
#endif  // PERFETTO_DCHECK_IS_ON()
}

// Debug builds track which scope is active to DCHECK that the user didn't
// misuse it.
// In order to do this, each scope needs to know its parent, which is something
// production builds do not need. So this macro conditionally passes pointer to
// "is active" field when creating a child scope depending on the build config.
// MAYBE_IS_ACTIVE macro controls this.
#if !PERFETTO_DCHECK_IS_ON()
#define MAYBE_IS_ACTIVE
#define MAYBE_PARENT_IS_ACTIVE
#define DCHECK_IS_ACTIVE_AND_RESET()
#define DCHECK_IS_ACTIVE()
#else
#define COMMA ,
#define MAYBE_IS_ACTIVE COMMA& is_active_
#define MAYBE_PARENT_IS_ACTIVE COMMA parent_is_active_
#define DCHECK_IS_ACTIVE() PERFETTO_DCHECK(is_active_)
#define DCHECK_IS_ACTIVE_AND_RESET() \
  do {                               \
    PERFETTO_DCHECK(is_active_);     \
    Reset();                         \
  } while (0)
#endif  // PERFETTO_DCHECK_IS_ON()

#if PERFETTO_DCHECK_IS_ON()
TracedValue::TracedValue(
    perfetto::protos::pbzero::DebugAnnotation* root_context,
    bool* parent_is_active)
    : root_context_(root_context), parent_is_active_(parent_is_active) {
  if (parent_is_active_) {
    PERFETTO_DCHECK(*parent_is_active_);
    *parent_is_active_ = false;
  }
}

TracedValue::TracedValue(
    perfetto::protos::pbzero::DebugAnnotation::NestedValue* nested_context,
    bool* parent_is_active)
    : nested_context_(nested_context), parent_is_active_(parent_is_active) {
  if (parent_is_active_) {
    PERFETTO_DCHECK(*parent_is_active_);
    *parent_is_active_ = false;
  }
}

TracedValue::TracedValue(TracedValue&& other)
    : root_context_(other.root_context_),
      nested_context_(other.nested_context_),
      is_active_(other.is_active_),
      parent_is_active_(other.parent_is_active_) {
  PERFETTO_DCHECK(other.is_active_);
  other.is_active_ = false;
}

TracedValue::~TracedValue() {
  Reset();
}

void TracedValue::Reset() {
  if (!is_active_)
    return;
  is_active_ = false;
  if (parent_is_active_)
    *parent_is_active_ = true;
}

TracedArray::TracedArray(
    perfetto::protos::pbzero::DebugAnnotation::NestedValue* value,
    bool* parent_is_active)
    : value_(value), parent_is_active_(parent_is_active) {
  if (parent_is_active_) {
    PERFETTO_DCHECK(*parent_is_active_);
    *parent_is_active_ = false;
  }
}

TracedArray::TracedArray(TracedArray&& other)
    : value_(other.value_),
      is_active_(other.is_active_),
      parent_is_active_(other.parent_is_active_) {
  PERFETTO_DCHECK(other.is_active_);
  other.is_active_ = false;
}

TracedArray::~TracedArray() {
  value_->Finalize();
  Reset();
}

void TracedArray::Reset() {
  if (!is_active_)
    return;
  is_active_ = false;
  if (parent_is_active_)
    *parent_is_active_ = true;
}

TracedDictionary::TracedDictionary(
    perfetto::protos::pbzero::DebugAnnotation::NestedValue* value,
    bool* parent_is_active)
    : value_(value), parent_is_active_(parent_is_active) {
  if (parent_is_active_) {
    PERFETTO_DCHECK(*parent_is_active_);
    *parent_is_active_ = false;
  }
}

TracedDictionary::TracedDictionary(TracedDictionary&& other)
    : value_(other.value_),
      is_active_(other.is_active_),
      parent_is_active_(other.parent_is_active_) {
  PERFETTO_DCHECK(other.is_active_);
  other.is_active_ = false;
}

TracedDictionary::~TracedDictionary() {
  value_->Finalize();
  Reset();
}

void TracedDictionary::Reset() {
  if (!is_active_)
    return;
  is_active_ = false;
  if (parent_is_active_)
    *parent_is_active_ = true;
}

#endif  // PERFETTO_DCHECK_IS_ON()

void TracedValue::WriteInt64(int64_t value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_int_value(value);
  } else {
    root_context_->set_int_value(value);
  }
}

void TracedValue::WriteUInt64(uint64_t value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_int_value(static_cast<int64_t>(value));
  } else {
    root_context_->set_uint_value(value);
  }
}

void TracedValue::WriteDouble(double value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_double_value(value);
  } else {
    root_context_->set_double_value(value);
  }
}

void TracedValue::WriteBoolean(bool value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_bool_value(value);
  } else {
    root_context_->set_bool_value(value);
  }
}

void TracedValue::WriteString(const char* value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_string_value(value);
  } else {
    root_context_->set_string_value(value);
  }
}

void TracedValue::WriteString(const std::string& value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_string_value(value);
  } else {
    root_context_->set_string_value(value);
  }
}

void TracedValue::WritePointer(const void* value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_int_value(reinterpret_cast<int64_t>(value));
  } else {
    root_context_->set_uint_value(reinterpret_cast<uint64_t>(value));
  }
}

TracedDictionary TracedValue::WriteDictionary() && {
  // Note: this passes |is_active_| bit to the parent to be picked up
  // later by the new TracedDictionary.
  DCHECK_IS_ACTIVE_AND_RESET();

  if (nested_context_) {
    PERFETTO_DCHECK(!nested_context_->is_finalized());
    nested_context_->set_nested_type(
        protos::pbzero::DebugAnnotation_NestedValue_NestedType_DICT);
    return TracedDictionary(nested_context_ MAYBE_PARENT_IS_ACTIVE);
  } else {
    PERFETTO_DCHECK(!root_context_->is_finalized());
    protos::pbzero::DebugAnnotation::NestedValue* value =
        root_context_->set_nested_value();
    value->set_nested_type(
        protos::pbzero::DebugAnnotation_NestedValue_NestedType_DICT);
    return TracedDictionary(value MAYBE_PARENT_IS_ACTIVE);
  }
}

TracedArray TracedValue::WriteArray() && {
  // Note: this passes |is_active_| bit to the parent to be picked up
  // later by the new TracedArray.
  DCHECK_IS_ACTIVE_AND_RESET();

  if (nested_context_) {
    PERFETTO_DCHECK(!nested_context_->is_finalized());
    nested_context_->set_nested_type(
        protos::pbzero::DebugAnnotation_NestedValue_NestedType_ARRAY);
    return TracedArray(nested_context_ MAYBE_PARENT_IS_ACTIVE);
  } else {
    PERFETTO_DCHECK(!root_context_->is_finalized());
    protos::pbzero::DebugAnnotation::NestedValue* value =
        root_context_->set_nested_value();
    value->set_nested_type(
        protos::pbzero::DebugAnnotation_NestedValue_NestedType_ARRAY);
    return TracedArray(value MAYBE_PARENT_IS_ACTIVE);
  }
}

TracedValue TracedArray::AppendItem() {
  DCHECK_IS_ACTIVE();
  return TracedValue(value_->add_array_values() MAYBE_IS_ACTIVE);
}

TracedDictionary TracedArray::AppendDictionary() {
  DCHECK_IS_ACTIVE();
  return AppendItem().WriteDictionary();
}

TracedArray TracedArray::AppendArray() {
  DCHECK_IS_ACTIVE();
  return AppendItem().WriteArray();
}

TracedValue TracedDictionary::AddItem(const char* key) {
  DCHECK_IS_ACTIVE();
  value_->add_dict_keys(key);
  return TracedValue(value_->add_dict_values() MAYBE_IS_ACTIVE);
}

TracedDictionary TracedDictionary::AddDictionary(const char* key) {
  DCHECK_IS_ACTIVE();
  return AddItem(key).WriteDictionary();
}

TracedArray TracedDictionary::AddArray(const char* key) {
  DCHECK_IS_ACTIVE();
  return AddItem(key).WriteArray();
}

}  // namespace perfetto
