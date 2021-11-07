/*
 * Copyright (C) 2018 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_UTIL_TRACE_BLOB_VIEW_H_
#define SRC_TRACE_PROCESSOR_UTIL_TRACE_BLOB_VIEW_H_

#include <stddef.h>
#include <stdint.h>

#include <limits>
#include <memory>

#include "perfetto/base/logging.h"
#include "perfetto/trace_processor/trace_blob.h"

namespace perfetto {
namespace trace_processor {

// A read-only view of a TraceBlob.
// This class is an equivalent of std::string_view for trace binary data, with
// a twist: it supports turning a TraceBlob into a refcounted reference. In this
// case the TraceBlobView acts directly as a shared_ptr, without requiring extra
// layers of indirection.
// The underlying TraceBlob will be freed once all the TraceBlobViews that refer
// to the same buffer have passed through the pipeline and been parsed.
// The overall idea is that a TraceBlob is passed around until it's written.
// When writing is done it transforms into a shared refcounted object which is
// held onto by one or more read-only TraceBlobView instances.
//
// In summary:
//  - TraceBlob: writable, move-only, single-instance.
//  - TraceBlobView: readable, copiable, multiple-instances can hold onto
//                   (differnt sub-slices of) the same refcounted TraceBlob.
class TraceBlobView {
 public:
  // Takes ownership of the passed |blob|.
  static constexpr size_t kWholeBlob = std::numeric_limits<size_t>::max();
  explicit TraceBlobView(TraceBlob blob,
                         size_t offset = 0,
                         size_t length = kWholeBlob) {
    PERFETTO_DCHECK(offset <= std::numeric_limits<uint32_t>::max());

    ownership_ = blob.ownership();
    data_ = blob.data() + offset;
    if (length == kWholeBlob) {
      length_ = static_cast<uint32_t>(blob.size() - offset);
    } else {
      PERFETTO_DCHECK(length <= std::numeric_limits<uint32_t>::max());
      PERFETTO_DCHECK(offset + length_ <= blob.size());
      length_ = static_cast<uint32_t>(length);
    }

    switch (blob.ownership()) {
      case TraceBlobOwnership::kRefcounted:
        blob_refcounted_ = new TraceBlob(std::move(blob));
        blob_refcounted_->IncRefcount();
        break;
      case TraceBlobOwnership::kMmaped:
      case TraceBlobOwnership::kNull:
        break;  // Nothing else to do.
    }
  }

  // Trivial empty ctor.
  TraceBlobView()
      : TraceBlobView(TraceBlobOwnership::kNull, nullptr, 0, nullptr) {}

  ~TraceBlobView() {
    if (PERFETTO_UNLIKELY(ownership_ == TraceBlobOwnership::kRefcounted)) {
      blob_refcounted_->DecRefcountAndDeleteIfZero();
    }
  }

  // Allow std::move().
  TraceBlobView(TraceBlobView&& other) noexcept { *this = std::move(other); }

  TraceBlobView& operator=(TraceBlobView&& other) noexcept {
    // Deliberately not checking for this != &other. Works in that case.
    data_ = other.data_;
    length_ = other.length_;
    blob_refcounted_ = other.blob_refcounted_;
    ownership_ = other.ownership_;
    other.ownership_ = TraceBlobOwnership::kNull;
    return *this;
  }

  // Disable copy operators. Use x.Copy() to get a copy.
  TraceBlobView(const TraceBlobView&) = delete;
  TraceBlobView& operator=(const TraceBlobView&) = delete;

  // [data, data+length] must be <= the current TraceBlobView.
  TraceBlobView slice(const uint8_t* data, size_t length) const {
    PERFETTO_DCHECK(length <= std::numeric_limits<uint32_t>::max());
    PERFETTO_DCHECK(data >= data_);
    PERFETTO_DCHECK(data + length <= data_ + length_);
    // The private ctor will increase the refcount if this is refcounted.
    return TraceBlobView(ownership_, data, static_cast<uint32_t>(length),
                         blob_refcounted_);
  }

  TraceBlobView copy() const { return slice(data_, length_); }

  bool operator==(const TraceBlobView& rhs) const {
    return (data_ == rhs.data_) && (length_ == rhs.length_) &&
           (blob_refcounted_ == rhs.blob_refcounted_) &&
           (ownership_ == rhs.ownership_);
  }
  bool operator!=(const TraceBlobView& rhs) const { return !(*this == rhs); }

  inline const uint8_t* data() const { return data_; }

  // TODO normalize names, inconsistent between TraceBlob and TraceBlobView.
  size_t length() const { return length_; }
  size_t size() const { return length_; }

 private:
  TraceBlobView(TraceBlobOwnership ownership,
                const uint8_t* data,
                uint32_t length,
                TraceBlob* blob)
      : data_(data),
        length_(length),
        ownership_(ownership),
        blob_refcounted_(blob) {
    if (ownership == TraceBlobOwnership::kRefcounted) {
      blob_refcounted_->IncRefcount();
    }
  }

  const uint8_t* data_ = nullptr;
  uint32_t length_ = 0;
  TraceBlobOwnership ownership_ = TraceBlobOwnership::kNull;

  // Only set when |ownersip_| = TraceBlobOwnership::kRefcounted;
  TraceBlob* blob_refcounted_ = nullptr;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_UTIL_TRACE_BLOB_VIEW_H_
