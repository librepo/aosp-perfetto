/*
 * Copyright (C) 2022 The Android Open Source Project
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

#pragma once

#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include <iterator>

namespace perfetto {
namespace trace_processor {

struct LogEntry {
  std::string tag;
  int64_t timestamp;
  std::string msg;

  bool operator==(const LogEntry& other) const {
    return other.tag == tag && other.timestamp == timestamp && other.msg == msg;
  }
  bool operator!=(const LogEntry& other) const { return !(*this == other); }
};

class LogRange {
 public:
  class Iterator : public std::iterator<std::input_iterator_tag, LogEntry> {
   public:
    explicit Iterator(Table::Iterator&& iter) : pos_(std::move(iter)) {
      cur_ = GetEntry();
    }
    explicit Iterator() {}
    Iterator& operator++() {
      pos_->Next();
      cur_ = GetEntry();
      return *this;
    }

    bool operator!=(const Iterator& other) const { return cur_ != other.cur_; }
    reference operator*() { return *cur_; }

   private:
    base::Optional<LogEntry> GetEntry() const;

    base::Optional<Table::Iterator> pos_;
    base::Optional<LogEntry> cur_;
  };

  LogRange(TraceProcessorContext* context_,
           const std::vector<Constraint>& filters) {
    auto log_tbl = context_->storage->mutable_android_log_table();
    tbl_ = log_tbl->Sort({log_tbl->ts().ascending()}).Filter(filters);
  }

  Iterator begin() { return Iterator(tbl_.IterateRows()); }
  Iterator end() { return Iterator(); }

 private:
  Table tbl_;
};

}  // namespace trace_processor
}  // namespace perfetto
