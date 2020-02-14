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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_STATUSOR_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_STATUSOR_H_

#include "perfetto/ext/base/optional.h"
#include "perfetto/trace_processor/status.h"

namespace perfetto {
namespace trace_processor {

// StatusOr is inside util for consistency with embedders of trace processor.
namespace util {

template <typename T>
class StatusOr {
 public:
  StatusOr(util::Status status) : status_(status) {
    PERFETTO_DCHECK(!status.ok());
  }
  StatusOr(const T& value) : status_(util::OkStatus()), value_(value) {}

  bool ok() const { return status_.ok(); }

  const T& value() const { return *value_; }

  const T& operator*() const { return *value_; }

 private:
  util::Status status_;
  base::Optional<T> value_;
};

}  // namespace util
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_STATUSOR_H_
