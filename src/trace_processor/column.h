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

#ifndef SRC_TRACE_PROCESSOR_COLUMN_H_
#define SRC_TRACE_PROCESSOR_COLUMN_H_

#include <stdint.h>
#include <string.h>
#include <deque>

#include "perfetto/base/logging.h"

namespace perfetto {
namespace trace_processor {

enum class ColumnType {
  kUint32,
  kInt64,

  // TODO(lalitm): these legacy types should eventually be removed.
  kRefType
};

// TODO(lalitm): this should eventually be removed or at least moved out of
// this file when the dependency of Column on RefType is broken.
enum RefType {
  kRefNoRef = 0,
  kRefUtid = 1,
  kRefCpuId = 2,
  kRefIrq = 3,
  kRefSoftIrq = 4,
  kRefUpid = 5,
  kRefGpuId = 6,
  kRefTrack = 7,
  kRefMax
};

class Table;

class Column {
 public:
  Column(const char* name, std::deque<uint32_t>* storage, Table* table);
  Column(const char* name, std::deque<int64_t>* storage, Table* table);
  Column(const char* name, std::deque<RefType>* storage, Table* table);

  const char* name() const { return name_; }

  uint32_t Size() const {
    switch (type_) {
      case ColumnType::kUint32:
        return static_cast<uint32_t>(uint32_storage_->size());
      case ColumnType::kInt64:
        return static_cast<uint32_t>(int64_storage_->size());
      case ColumnType::kRefType:
        return static_cast<uint32_t>(ref_type_storage_->size());
    }
    PERFETTO_FATAL("Invalid type");
  }

 protected:
  const std::deque<uint32_t>* uint32_storage_ = nullptr;
  const std::deque<int64_t>* int64_storage_ = nullptr;

  const std::deque<RefType>* ref_type_storage_ = nullptr;

 private:
  Column(const char* name, Table* table, ColumnType type);

  const char* name_ = nullptr;
  Table* table_ = nullptr;
  ColumnType type_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_COLUMN_H_
