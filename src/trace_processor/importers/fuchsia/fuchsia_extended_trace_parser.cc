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

#include "src/trace_processor/importers/fuchsia/fuchsia_extended_trace_parser.h"

#include "src/trace_processor/forwarding_trace_parser.h"
#include "src/trace_processor/trace_sorter.h"

#include "src/trace_processor/util/status_macros.h"

#include <memory>

namespace perfetto {
namespace trace_processor {

namespace {

// https://www.gnu.org/software/tar/manual/html_node/Standard.html
struct RawHeader {
  char name[100];
  char mode[8];
  char uid[8];
  char gid[8];
  char size[12];
  char mtime[12];
  char checksum[8];
  char typeflag;
  char linkname[100];
  char magic[6];
  char version[2];
  char uname[32];
  char gname[32];
  char devmajor[8];
  char devminor[8];
  char prefix[155];
  char padding[12];
};

template <typename It>
bool IsZero(It begin, It end) {
  return std::all_of(begin, end, [](uint8_t value) { return value == 0; });
}

}  // namespace

FuchsiaExtendedTraceParser::FuchsiaExtendedTraceParser(
    TraceProcessorContext* context)
    : context_(context) {}

FuchsiaExtendedTraceParser::~FuchsiaExtendedTraceParser() = default;

util::Status FuchsiaExtendedTraceParser::Parse(std::unique_ptr<uint8_t[]> data,
                                               size_t size) {
  auto begin = data.get();
  auto end = data.get() + size;
  PERFETTO_DCHECK(begin != end);

  while (begin < end) {
    auto remaining_size = static_cast<size_t>(std::distance(begin, end));

    if (state_ == kReadingHeader) {
      PERFETTO_DCHECK(header_buffer_.size() < 512);
      auto amount_to_read =
          std::min(remaining_size, 512 - header_buffer_.size());
      header_buffer_.insert(header_buffer_.end(), begin,
                            begin + amount_to_read);
      begin += amount_to_read;

      if (header_buffer_.size() == 512) {
        if (IsZero(header_buffer_.begin(), header_buffer_.end())) {
          state_ = kReadingTerminator;
        } else {
          RawHeader raw_header;
          memcpy(&raw_header, header_buffer_.data(), 512);
          if (strcmp(raw_header.magic, "ustar") != 0) {
            return util::ErrStatus("Got unexpected tar header magic \"%s\"",
                                   raw_header.magic);
          }

          current_file_read_ = 0;
          current_file_size_ = strtoull(raw_header.size, nullptr, 8);
          inner_reader_.reset(new ForwardingTraceParser(context_));
          state_ = kReadingFile;
        }
        header_buffer_.clear();
      }
    } else if (state_ == kReadingFile) {
      auto amount_of_file_left_to_read =
          current_file_size_ - current_file_read_;
      auto amount_to_read =
          std::min(remaining_size, amount_of_file_left_to_read);

      std::unique_ptr<uint8_t[]> inner_buffer;
      // Special case: If |data| only contains file data to pass to
      // |inner_reader_|, then we can just pass |data| directly.
      if (begin == data.get() && amount_to_read == size) {
        inner_buffer = std::move(data);
      } else {
        inner_buffer.reset(new uint8_t[amount_to_read]);
        std::copy(begin, begin + amount_to_read, inner_buffer.get());
      }
      begin += amount_to_read;
      current_file_read_ += amount_to_read;

      RETURN_IF_ERROR(
          inner_reader_->Parse(std::move(inner_buffer), amount_to_read));

      if (current_file_read_ == current_file_size_) {
        state_ = kReadingFilePadding;
        amount_of_padding_read_ = 0;
        amount_of_padding_to_read_ = (current_file_size_ == 0)
                                         ? (0)
                                         : (512 - (current_file_size_ % 512));
      }
    } else if (state_ == kReadingFilePadding) {
      auto amount_to_discard =
          std::min(amount_of_padding_to_read_, remaining_size);
      amount_of_padding_read_ += amount_to_discard;
      begin += amount_to_discard;

      if (amount_of_padding_read_ == amount_of_padding_to_read_) {
        state_ = kReadingHeader;
      }
    } else if (state_ == kReadingTerminator) {
      auto amount_to_read =
          std::min(remaining_size, 512 - header_buffer_.size());
      header_buffer_.insert(header_buffer_.end(), begin,
                            begin + amount_to_read);
      begin += amount_to_read;

      if (header_buffer_.size() == 512) {
        if (!IsZero(header_buffer_.begin(), header_buffer_.end())) {
          return base::Status("Expected terminating 512-byte 0 block");
        }
        PERFETTO_CHECK(begin == end);
        state_ = kDone;
      }
    }
  }

  return base::OkStatus();
}

void FuchsiaExtendedTraceParser::NotifyEndOfFile() {
  PERFETTO_CHECK(state_ == kDone);
}

}  // namespace trace_processor
}  // namespace perfetto
