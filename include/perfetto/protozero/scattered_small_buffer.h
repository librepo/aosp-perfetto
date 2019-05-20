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

#ifndef INCLUDE_PERFETTO_PROTOZERO_SCATTERED_SMALL_BUFFER_H_
#define INCLUDE_PERFETTO_PROTOZERO_SCATTERED_SMALL_BUFFER_H_

#include <memory>

#include "perfetto/base/export.h"
#include "perfetto/base/logging.h"
#include "perfetto/protozero/scattered_stream_writer.h"

namespace protozero {

class PERFETTO_EXPORT ScatteredSmallBuffer
    : public ScatteredStreamWriter::Delegate {
 public:
  ScatteredSmallBuffer();
  ~ScatteredSmallBuffer() override;

  // protozero::ScatteredStreamWriter::Delegate implementation.
  ContiguousMemoryRange GetNewBuffer() override {
    return protozero::ContiguousMemoryRange{buf_, buf_ + sizeof(buf_)};
  }

  inline ContiguousMemoryRange GetWritten() {
    return {buf_, buf_ + sizeof(buf_) - writer_->bytes_available()};
  }

  void set_writer(ScatteredStreamWriter* writer) { writer_ = writer; }

 private:
  ScatteredStreamWriter* writer_ = nullptr;
  uint8_t buf_[1024];
};

}  // namespace protozero

#endif  // INCLUDE_PERFETTO_PROTOZERO_SCATTERED_SMALL_BUFFER_H_
