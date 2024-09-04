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

#include "src/protovm/executor.h"

namespace perfetto {
namespace protovm {

AbstractExecutor::~AbstractExecutor() = default;

RepeatedFieldIterator Executor::IterateRepeatedField(ReadCursor src,
                                                     WriteCursor dst,
                                                     CursorEnum selected_cursor,
                                                     uint32_t field_id) const {
  (void)src;
  (void)dst;
  (void)selected_cursor;
  (void)field_id;
  return RepeatedFieldIterator{};  // TODO
}

}  // namespace protovm
}  // namespace perfetto
