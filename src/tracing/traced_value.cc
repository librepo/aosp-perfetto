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
#if !PERFETTO_DCHECK_IS_ON()
  return TracedValueWriter(context);
#else
  return TracedValueWriter(context, nullptr);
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
TracedValueWriter::TracedValueWriter(
    perfetto::protos::pbzero::DebugAnnotation* root_context,
    bool* parent_is_active)
    : root_context_(root_context), parent_is_active_(parent_is_active) {
  if (parent_is_active_) {
    PERFETTO_DCHECK(*parent_is_active_);
    *parent_is_active_ = false;
  }
}

TracedValueWriter::TracedValueWriter(
    perfetto::protos::pbzero::DebugAnnotation::NestedValue* nested_context,
    bool* parent_is_active)
    : nested_context_(nested_context), parent_is_active_(parent_is_active) {
  if (parent_is_active_) {
    PERFETTO_DCHECK(*parent_is_active_);
    *parent_is_active_ = false;
  }
}

TracedValueWriter::TracedValueWriter(TracedValueWriter&& other)
    : root_context_(other.root_context_),
      nested_context_(other.nested_context_),
      is_active_(other.is_active_),
      parent_is_active_(other.parent_is_active_) {
  PERFETTO_DCHECK(other.is_active_);
  other.is_active_ = false;
}

TracedValueWriter::~TracedValueWriter() {
  Reset();
}

void TracedValueWriter::Reset() {
  if (!is_active_)
    return;
  is_active_ = false;
  if (parent_is_active_)
    *parent_is_active_ = true;
}

TracedValueWriter::ArrayScope::ArrayScope(
    perfetto::protos::pbzero::DebugAnnotation::NestedValue* value,
    bool* parent_is_active)
    : value_(value), parent_is_active_(parent_is_active) {
  if (parent_is_active_) {
    PERFETTO_DCHECK(*parent_is_active_);
    *parent_is_active_ = false;
  }
}

TracedValueWriter::ArrayScope::ArrayScope(ArrayScope&& other)
    : value_(other.value_),
      is_active_(other.is_active_),
      parent_is_active_(other.parent_is_active_) {
  PERFETTO_DCHECK(other.is_active_);
  other.is_active_ = false;
}

TracedValueWriter::ArrayScope::~ArrayScope() {
  value_->Finalize();
  Reset();
}

void TracedValueWriter::ArrayScope::Reset() {
  if (!is_active_)
    return;
  is_active_ = false;
  if (parent_is_active_)
    *parent_is_active_ = true;
}

TracedValueWriter::DictionaryScope::DictionaryScope(
    perfetto::protos::pbzero::DebugAnnotation::NestedValue* value,
    bool* parent_is_active)
    : value_(value), parent_is_active_(parent_is_active) {
  if (parent_is_active_) {
    PERFETTO_DCHECK(*parent_is_active_);
    *parent_is_active_ = false;
  }
}

TracedValueWriter::DictionaryScope::DictionaryScope(DictionaryScope&& other)
    : value_(other.value_),
      is_active_(other.is_active_),
      parent_is_active_(other.parent_is_active_) {
  PERFETTO_DCHECK(other.is_active_);
  other.is_active_ = false;
}

TracedValueWriter::DictionaryScope::~DictionaryScope() {
  value_->Finalize();
  Reset();
}

void TracedValueWriter::DictionaryScope::Reset() {
  if (!is_active_)
    return;
  is_active_ = false;
  if (parent_is_active_)
    *parent_is_active_ = true;
}

#endif  // PERFETTO_DCHECK_IS_ON()

void TracedValueWriter::WriteInteger(int64_t value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_int_value(value);
  } else {
    root_context_->set_int_value(value);
  }
}

void TracedValueWriter::WriteUnsignedInteger(uint64_t value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_int_value(static_cast<int64_t>(value));
  } else {
    root_context_->set_uint_value(value);
  }
}

void TracedValueWriter::WriteDouble(double value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_double_value(value);
  } else {
    root_context_->set_double_value(value);
  }
}

void TracedValueWriter::WriteBoolean(bool value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_bool_value(value);
  } else {
    root_context_->set_bool_value(value);
  }
}

void TracedValueWriter::WriteString(const char* value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_string_value(value);
  } else {
    root_context_->set_string_value(value);
  }
}

void TracedValueWriter::WriteString(const std::string& value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_string_value(value);
  } else {
    root_context_->set_string_value(value);
  }
}

void TracedValueWriter::WritePointer(const void* value) && {
  DCHECK_IS_ACTIVE_AND_RESET();
  if (nested_context_) {
    nested_context_->set_int_value(reinterpret_cast<int64_t>(value));
  } else {
    root_context_->set_uint_value(reinterpret_cast<uint64_t>(value));
  }
}

TracedValueWriter::DictionaryScope TracedValueWriter::WriteDictionary() && {
  // Note: this passes |is_active_| bit to the parent to be picked
  // later by the new DictionaryScope.
  DCHECK_IS_ACTIVE_AND_RESET();

  if (nested_context_) {
    PERFETTO_DCHECK(!nested_context_->is_finalized());
    nested_context_->set_nested_type(
        protos::pbzero::DebugAnnotation_NestedValue_NestedType_DICT);
    return DictionaryScope(nested_context_ MAYBE_PARENT_IS_ACTIVE);
  } else {
    PERFETTO_DCHECK(!root_context_->is_finalized());
    protos::pbzero::DebugAnnotation::NestedValue* value =
        root_context_->set_nested_value();
    value->set_nested_type(
        protos::pbzero::DebugAnnotation_NestedValue_NestedType_DICT);
    return DictionaryScope(value MAYBE_PARENT_IS_ACTIVE);
  }
}

TracedValueWriter::ArrayScope TracedValueWriter::WriteArray() && {
  // Note: this passes |is_active_| bit to the parent to be picked
  // later by the new ArrayScope.
  DCHECK_IS_ACTIVE_AND_RESET();

  if (nested_context_) {
    PERFETTO_DCHECK(!nested_context_->is_finalized());
    nested_context_->set_nested_type(
        protos::pbzero::DebugAnnotation_NestedValue_NestedType_ARRAY);
    return ArrayScope(nested_context_ MAYBE_PARENT_IS_ACTIVE);
  } else {
    PERFETTO_DCHECK(!root_context_->is_finalized());
    protos::pbzero::DebugAnnotation::NestedValue* value =
        root_context_->set_nested_value();
    value->set_nested_type(
        protos::pbzero::DebugAnnotation_NestedValue_NestedType_ARRAY);
    return ArrayScope(value MAYBE_PARENT_IS_ACTIVE);
  }
}

TracedValueWriter TracedValueWriter::ArrayScope::AppendItem() {
  DCHECK_IS_ACTIVE();
  return TracedValueWriter(value_->add_array_values() MAYBE_IS_ACTIVE);
}

TracedValueWriter::DictionaryScope
TracedValueWriter::ArrayScope::AppendDictionary() {
  DCHECK_IS_ACTIVE();
  return AppendItem().WriteDictionary();
}

TracedValueWriter::ArrayScope TracedValueWriter::ArrayScope::AppendArray() {
  DCHECK_IS_ACTIVE();
  return AppendItem().WriteArray();
}

TracedValueWriter TracedValueWriter::DictionaryScope::AddItem(const char* key) {
  DCHECK_IS_ACTIVE();
  value_->add_dict_keys(key);
  return TracedValueWriter(value_->add_dict_values() MAYBE_IS_ACTIVE);
}

TracedValueWriter::DictionaryScope
TracedValueWriter::DictionaryScope::AddDictionary(const char* key) {
  DCHECK_IS_ACTIVE();
  return AddItem(key).WriteDictionary();
}

TracedValueWriter::ArrayScope TracedValueWriter::DictionaryScope::AddArray(
    const char* key) {
  DCHECK_IS_ACTIVE();
  return AddItem(key).WriteArray();
}

}  // namespace perfetto
