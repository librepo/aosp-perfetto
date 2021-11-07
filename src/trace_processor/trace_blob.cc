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

#include "perfetto/trace_processor/trace_blob.h"

#include <stdlib.h>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/utils.h"

namespace perfetto {
namespace trace_processor {

TraceBlob::TraceBlob(FromMmap, void* data, size_t size)
    : TraceBlob(TraceBlobOwnership::kMmaped,
                static_cast<uint8_t*>(data),
                size) {}

TraceBlob::TraceBlob(Allocate, size_t size)
    : TraceBlob(TraceBlobOwnership::kRefcounted, new uint8_t[size], size) {
  PERFETTO_CHECK(data_);
}

TraceBlob::TraceBlob(TakeOwnership, std::unique_ptr<uint8_t[]> buf, size_t size)
    : TraceBlob(TraceBlobOwnership::kRefcounted, buf.release(), size) {}

TraceBlob::~TraceBlob() {
  switch (ownership_) {
    case TraceBlobOwnership::kRefcounted:
      PERFETTO_CHECK(refcount_ == 0);
      delete[] data_;
      data_ = nullptr;
      size_ = 0;
      break;

    case TraceBlobOwnership::kMmaped:
    case TraceBlobOwnership::kNull:
      // Nothing to do.
      break;
  }
}

TraceBlob& TraceBlob::operator=(TraceBlob&& other) noexcept {
  if (this == &other)
    return *this;
  static_assert(sizeof(*this) == base::AlignUp<sizeof(void*)>(
                                     sizeof(data_) + sizeof(size_) +
                                     sizeof(ownership_) + sizeof(refcount_)),
                "TraceBlob move operator needs updating");
  data_ = other.data_;
  size_ = other.size_;
  ownership_ = other.ownership_;
  refcount_ = other.refcount_;
  other.refcount_ = 0;
  other.data_ = nullptr;
  other.size_ = 0;
  other.ownership_ = TraceBlobOwnership::kNull;
  return *this;
}

}  // namespace trace_processor
}  // namespace perfetto
