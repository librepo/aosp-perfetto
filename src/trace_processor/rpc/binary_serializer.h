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

#ifndef SRC_TRACE_PROCESSOR_RPC_RPC_TABLE_SERIALIZER_H_
#define SRC_TRACE_PROCESSOR_RPC_RPC_TABLE_SERIALIZER_H_

#include <memory>
#include <vector>

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#include "src/trace_processor/iterator_impl.h"

namespace perfetto {
namespace trace_processor {

class BinarySerializer {
 public:
  explicit BinarySerializer(IteratorImpl);
  BinarySerializer(const BinarySerializer&) = delete;
  BinarySerializer& operator=(const BinarySerializer&) = delete;

  size_t Serialize(void* out_buf, size_t out_buf_size);

 private:
  size_t SerializeColumnNames(uint8_t* wptr, uint8_t* end);
  size_t SerializeBatch(uint8_t* wptr, uint8_t* end);

  IteratorImpl iter_;
  const uint32_t num_cols_;
  bool did_write_column_names_ = false;
  bool eof_reached_ = false;
  uint32_t col_ = UINT32_MAX;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_RPC_RPC_TABLE_SERIALIZER_H_
