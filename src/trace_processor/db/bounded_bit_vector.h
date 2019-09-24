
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

#ifndef SRC_TRACE_PROCESSOR_DB_BOUNDED_BIT_VECTOR_H_
#define SRC_TRACE_PROCESSOR_DB_BOUNDED_BIT_VECTOR_H_

#include "src/trace_processor/db/bit_vector.h"

namespace perfetto {
namespace trace_processor {

// A wrapper for a bitvector which optimizes for the common case where we have
// a range of rows which are all set or unset.
//
// TODO(lalitm): currently the algorithms in this class are simplistic; they use
// bounds only if the whole bitvector can be represented using a single bool.
// Otherwise, they switch to using the BitVector straightaway.
//
// There is addtional room for optimization here by starting with a range which
// true/false, then containing the data in the bitvector followed by another
// true/false range. This situation occurs when we have a bounded filter on a
// sorted column (e.g. timestamp) followed by more complex conditions on the
// bounded range.
class BoundedBitVector {
 public:
 private:
  bool range_ = true;

  // Only used if |range_| == true.
  uint32_t start_idx = 0;
  uint32_t end_idx = 0;

  // Only used if |range_| == false.
  BitVector bv_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_BOUNDED_BIT_VECTOR_H_
