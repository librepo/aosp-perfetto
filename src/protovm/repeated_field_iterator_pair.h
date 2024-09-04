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

#ifndef SRC_PROTOVM_REPEATED_FIELD_ITERATOR_PAIR_H_
#define SRC_PROTOVM_REPEATED_FIELD_ITERATOR_PAIR_H_

#include <tuple>
#include <variant>

#include "src/protovm/ro_cursor.h"
#include "src/protovm/rw_proto.h"

namespace perfetto {
namespace protovm {

class RepeatedFieldIteratorPair {
 public:
  RepeatedFieldIteratorPair()
      : src_{RoCursor::RepeatedFieldIterator{}}, dst_{RwProto::Cursor{}} {}

  RepeatedFieldIteratorPair(RoCursor::RepeatedFieldIterator src,
                            RwProto::Cursor dst)
      : src_{src}, dst_{dst} {}

  RepeatedFieldIteratorPair(RoCursor src,
                            RwProto::Cursor::RepeatedFieldIterator dst)
      : src_{src}, dst_{dst} {}

  RepeatedFieldIteratorPair& operator++() {
    if (std::holds_alternative<RoCursor::RepeatedFieldIterator>(src_)) {
      ++std::get<RoCursor::RepeatedFieldIterator>(src_);
      return *this;
    }
    ++std::get<RwProto::Cursor::RepeatedFieldIterator>(dst_);
    return *this;
  }
  std::tuple<RoCursor, RwProto::Cursor> operator*() const {
    RoCursor src = GetCursor(src_);
    RwProto::Cursor dst = GetCursor(dst_);
    return {src, dst};
  }

  explicit operator bool() const {
    if (std::holds_alternative<RoCursor::RepeatedFieldIterator>(src_)) {
      return static_cast<bool>(std::get<RoCursor::RepeatedFieldIterator>(src_));
    }
    return static_cast<bool>(
        std::get<RwProto::Cursor::RepeatedFieldIterator>(dst_));
  }

 private:
  std::variant<RoCursor, RoCursor::RepeatedFieldIterator> src_;
  std::variant<RwProto::Cursor, RwProto::Cursor::RepeatedFieldIterator> dst_;

  template <class CursorType, class IteratorType>
  CursorType GetCursor(const std::variant<CursorType, IteratorType>& v) const {
    if (std::holds_alternative<CursorType>(v)) {
      return std::get<CursorType>(v);
    }
    return *std::get<IteratorType>(v);
  }
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_REPEATED_FIELD_ITERATOR_PAIR_H_
