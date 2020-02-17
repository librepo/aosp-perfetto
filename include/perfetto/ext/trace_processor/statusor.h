/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_STATUSOR_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_STATUSOR_H_

#include "perfetto/ext/base/optional.h"
#include "perfetto/trace_processor/status.h"

namespace perfetto {
namespace trace_processor {

// StatusOr is inside util for consistency with embedders of trace processor.
namespace util {

// Represents either a value of type T or an error of type util::Status.
template <typename T>
class StatusOr {
 public:
  // Creates a StatusOr with a successful result of |value|.
  StatusOr(const T& value) : status_(util::OkStatus()), value_(value) {}

  // Creates a StatusOr with an error represented by util::Status.
  // Note: status.ok() == false is a precondition for this constructor.
  StatusOr(util::Status status) : status_(status) {
    PERFETTO_DCHECK(!status.ok());
  }

  // Returns whether this StatusOr has a value.
  bool ok() const { return status_.ok(); }

  // Returns the value held inside the StatusOr.
  // Should only be called when |ok()| returns true.
  const T& value() const { return *value_; }

  // Returns the value held inside the StatusOr.
  // Should only be called when |ok()| returns true.
  const T& operator*() const { return *value_; }

 private:
  util::Status status_;
  base::Optional<T> value_;
};

}  // namespace util
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_STATUSOR_H_
