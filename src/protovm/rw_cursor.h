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

#ifndef SRC_PROTOVM_RW_CURSOR_H_
#define SRC_PROTOVM_RW_CURSOR_H_

#include <cstdint>
#include <tuple>

#include "src/protovm/status.h"

namespace perfetto {
namespace protovm {

class RwCursor {
 public:
  class RepeatedFieldIterator {
   public:
    RepeatedFieldIterator& operator++() {
      // TODO: implement
      return *this;
    }

    RwCursor operator*() const {
      // TODO: implement
      return RwCursor();
    }

    explicit operator bool() const {
      // TODO: implement
      return false;
    }
  };

  bool HasField(uint32_t) {
    // TODO: implement
    return true;
  }
  Status EnterField(uint32_t) {
    // TODO: implement
    return Status::OK;
  }
  Status EnterRepeatedField(uint32_t, uint32_t) {
    // TODO: implement
    return Status::OK;
  }
  std::tuple<RepeatedFieldIterator, Status> IterateRepeatedField(uint32_t) {
    // TODO; implement
    return {RepeatedFieldIterator{}, Status::ERROR};
  }
  std::tuple<uint64_t, Status> GetVarIntValue() const {
    // TODO: implement
    return {0, Status::OK};
  }
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_RW_CURSOR_H_
