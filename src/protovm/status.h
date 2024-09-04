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

// TODO: wrap Status into a Result<T> type (?). E.g. something like:
/*
  Result<void> Foo();

  Result<int> Bar() {
    auto result = Foo();
    if (!result.Ok()) {
      return result.As<int>();
    }

    DoSomething(result.Get());
    ...

    if (abort) {
      return Result::Abort<int>();
    }

    return Result::Ok(value);
  }
*/
enum class Status : uint8_t {
  kOk,
  kError,

  // Typically indicates a fundamental issue with the VM's program being
  // executed and it is preceded by a PERFETTO_ELOG message explaining the
  // issue. The interpreter will abort the program execution.
  kAbort,
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_STATUS_H_
