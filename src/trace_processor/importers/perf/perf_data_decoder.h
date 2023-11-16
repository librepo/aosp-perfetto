
/*
 * Copyright (C) 2023 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_DECODER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_DECODER_H_

#include <cstdint>
#include <string>
#include "local_perf_event.h"

#include "perfetto/base/logging.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/trace_blob_view.h"

namespace perfetto {
namespace trace_processor {
namespace perf_file {
struct Section;
}

struct PerfRecordData {
  perf_event_header header;
  ::protozero::ConstBytes payload;
};

class PerfDataDecoder {
 public:
  explicit PerfDataDecoder(::protozero::ConstBytes bytes)
      : buffer_(bytes), current_(buffer_.data) {}

  explicit PerfDataDecoder(const TraceBlobView* view)
      : PerfDataDecoder(::protozero::ConstBytes{view->data(), view->size()}) {}

  template <typename Integer,
            typename = std::enable_if_t<std::is_integral<Integer>::value>>
  bool ReadInteger(Integer& value) {
    return Read(&value, sizeof(value));
  }

  bool Advance(size_t size);
  bool ReadBytes(size_t size, ::protozero::ConstBytes& bytes);
  bool ReadChars(size_t size, ::protozero::ConstChars& chars);
  bool AppendBytes(size_t size, std::vector<uint8_t>& out);

  bool ReadSection(perf_file::Section& section);
  bool ReadRecord(PerfRecordData& data);
  bool ReadPerfEventHeader(perf_event_header& header);
  bool ReadPerfEventAttr(perf_event_attr& attr, size_t attr_size);

  bool ReadCString(std::string& out);
  bool ReadString(std::string& out);

  void ConsumeAll(std::vector<uint8_t>& dest);

  size_t bytes_left() const {
    PERFETTO_CHECK(end() >= current_);
    return static_cast<size_t>(end() - current_);
  }

 private:
  bool Read(void* dest, size_t size);

  const uint8_t* end() const { return buffer_.data + buffer_.size; }

  ::protozero::ConstBytes buffer_;
  const uint8_t* current_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_DECODER_H_
