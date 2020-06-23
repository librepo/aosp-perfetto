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

#ifndef SRC_TRACE_PROCESSOR_RPC_BINARY_SERIALIZER_H_
#define SRC_TRACE_PROCESSOR_RPC_BINARY_SERIALIZER_H_

#include <memory>
#include <vector>

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#include "perfetto/ext/base/byte_vector.h"

namespace perfetto {
namespace trace_processor {

class Iterator;
class IteratorImpl;

// The way this is supposed to be used is: TODO explain batching
class BinarySerializer {
 public:
  static constexpr uint8_t kSectionColNames = 'C';
  static constexpr uint8_t kSectionCellBatch = 'D';
  static constexpr uint8_t kSectionEOF = 'Z';  // This is the last batch.

  static constexpr uint8_t kSubSectionCellTypes = 't';
  static constexpr uint8_t kSubSectionBinPayload = 'b';
  static constexpr uint8_t kSubSectionStrPayload = 's';

  static constexpr uint8_t kCellTypeEof = 0x00;
  static constexpr uint8_t kCellTypeInt8 = 0x01;
  static constexpr uint8_t kCellTypeInt16 = 0x02;
  static constexpr uint8_t kCellTypeInt32 = 0x03;
  static constexpr uint8_t kCellTypeInt64 = 0x04;
  static constexpr uint8_t kCellTypeDouble = 0x05;
  static constexpr uint8_t kCellTypeString = 0x06;
  static constexpr uint8_t kCellTypeBytes = 0x07;
  static constexpr uint8_t kCellTypeNull = 0x0f;

  explicit BinarySerializer(Iterator);
  ~BinarySerializer();
  BinarySerializer(const BinarySerializer&) = delete;
  BinarySerializer& operator=(const BinarySerializer&) = delete;

  void Serialize(base::ByteVector*);

  void set_batch_size_for_testing(uint32_t cells_per_batch, uint32_t thres) {
    cells_per_batch_ = cells_per_batch;
    batch_split_threshold_ = thres;
  }

 private:
  void SerializeColumnNames(base::ByteVector*);
  void SerializeBatch(base::ByteVector*);
  void SerializeError(base::ByteVector*);

  std::unique_ptr<IteratorImpl> iter_;
  const uint32_t num_cols_;
  bool did_write_column_names_ = false;
  bool eof_reached_ = false;
  uint32_t col_ = UINT32_MAX;

  // Overridable for testing only.
  uint32_t cells_per_batch_ = 1024;
  uint32_t batch_split_threshold_ = 1024 * 64;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_RPC_BINARY_SERIALIZER_H_
