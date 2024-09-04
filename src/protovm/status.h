/*
 * Copyright (C) 2024 The Android Open Source Project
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

#ifndef SRC_PROTOVM_STATUS_H_
#define SRC_PROTOVM_STATUS_H_

#include <cstdint>

namespace perfetto {
namespace protovm {

#define PERFETTO_RETURN_IF_STATUS_NOT_OK(status)    \
  do {                                              \
    if (status != perfetto::protovm::Status::kOk) { \
      return status;                                \
    }                                               \
  } while (0)

#define PERFETTO_RETURN_IF_STATUS_NOT_OK_2(status, return_value) \
  do {                                                           \
    if (status != perfetto::protovm::Status::kOk) {              \
      return return_value;                                       \
    }                                                            \
  } while (0)

// TODO: we have lots of ugly return values like std::tuple<ReturnType, Status>.
// It'd be nice to replace them with something that resambles to
// std::expected<ReturnType, Status> or base::StatusOr.
enum class Status : uint8_t {
  kOk,
  kError,

  // It causes an abort of the whole VM's program. Typically indicates a
  // fundamental issue with the program and requires developer's intervention.
  // It should be preceded by a PERFETTO_ELOG message explaining the issue so
  // that developers can take action accordingly.
  kAbort,
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_STATUS_H_
