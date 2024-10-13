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

#include "src/trace_processor/importers/tar/tar_trace_reader.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <utility>

#include "perfetto/base/compiler.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/forwarding_trace_parser.h"
#include "src/trace_processor/importers/zip/zip_trace_reader.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::trace_processor::tar_importer {
namespace {

struct TarHeader {
  char name[100];
  char mode[8];
  char uid[8];
  char gid[8];
  char size[12];
  char mtime[12];
  char chksum[8];
  char typeflag;
  char linkname[100];
  char padding[255];
};

}  // namespace

TarTraceReader::TarTraceReader(TraceProcessorContext* context)
    : context_(context) {}
TarTraceReader::~TarTraceReader() = default;

base::Status TarTraceReader::Parse(TraceBlobView tbv) {
  reader_.PushBack(std::move(tbv));
  auto it = reader_.GetIterator();
  for (bool cnt = true; cnt;) {
    switch (state_.index()) {
      case base::variant_index<State, HeaderState>(): {
        ASSIGN_OR_RETURN(cnt, ParseHeader(it));
        break;
      }
      case base::variant_index<State, FileState>():
        ASSIGN_OR_RETURN(cnt, ParseContents(it));
        break;
    }
  }
  reader_.PopFrontUntil(it.file_offset());
  return base::OkStatus();
}

base::StatusOr<bool> TarTraceReader::ParseHeader(Iterator& it) {
  auto header = it.MaybeRead(512);
  if (!header) {
    return false;
  }
  const uint8_t* ptr = header->data();
  bool is_all_zeros = true;
  for (uint32_t i = 0; i < 512; ++i) {
    is_all_zeros = is_all_zeros && ptr[i] == 0;
  }
  if (is_all_zeros) {
    return true;
  }
  const auto* hdr = reinterpret_cast<const TarHeader*>(ptr);
  auto size = base::StringToUInt32(
      std::string(hdr->size, base::ArraySize(hdr->size)), 8);
  if (!size) {
    return base::ErrStatus(
        "TAR parser: Failed to parse size in file header as integer %s",
        hdr->size);
  }
  auto chunk_reader = std::make_unique<ForwardingTraceParser>(context_);
  state_ = FileState{*size, *size, chunk_reader.get()};
  context_->chunk_readers.push_back(std::move(chunk_reader));
  return true;
}

base::StatusOr<bool> TarTraceReader::ParseContents(Iterator& it) {
  auto& state = std::get<FileState>(state_);
  if (state.remaining == 0) {
    size_t padding = (512 - (state.size % 512)) % 512;
    if (!it.MaybeAdvance(padding)) {
      return false;
    }
    RETURN_IF_ERROR(state.parser->NotifyEndOfFile());
    state_ = HeaderState{};
    return true;
  }
  auto tbv = it.MaybeReadWithoutCopy(state.remaining);
  if (!tbv) {
    return false;
  }
  state.remaining -= tbv->size();
  RETURN_IF_ERROR(state.parser->Parse(std::move(*tbv)));
  return true;
}

base::Status TarTraceReader::NotifyEndOfFile() {
  if (!reader_.empty() ||
      state_.index() != base::variant_index<State, HeaderState>()) {
    return base::ErrStatus("TAR parser: trace is incomplete");
  }
  return base::OkStatus();
}

}  // namespace perfetto::trace_processor::tar_importer
