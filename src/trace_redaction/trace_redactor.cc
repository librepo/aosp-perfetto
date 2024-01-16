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

#include "src/trace_redaction/trace_redactor.h"

#include <sys/mman.h>
#include <unistd.h>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "src/trace_redaction/trace_redaction_framework.h"
#include "include/perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "protos/perfetto/trace/trace.pbzero.h"

namespace perfetto::trace_redaction {
namespace {

using Trace = protos::pbzero::Trace;
using TracePacket = protos::pbzero::TracePacket;

// Basic scoped objects (similar to base::ScopedResource) to make sure page
// resources are cleaned-up.
struct MappedFile {
  void* start_address;
  size_t size;

  MappedFile() : start_address(MAP_FAILED), size(0) {}

  ~MappedFile() {
    if (start_address != MAP_FAILED) {
      munmap(start_address, size);
    }
  }

  MappedFile(const MappedFile&) = delete;
  MappedFile& operator=(const MappedFile&) = delete;
  MappedFile(MappedFile&&) = delete;
  MappedFile& operator=(MappedFile&&) = delete;
};

}  // namespace

TraceRedactor::Listener::~Listener() = default;

TraceRedactor::TraceRedactor() = default;

TraceRedactor::~TraceRedactor() = default;

base::Status TraceRedactor::Redact(std::string_view source_filename,
                                   Context* context,
                                   Listener* listener) const {
  const std::string source_filename_str(source_filename);

  base::ScopedFile file_handle(base::OpenFile(source_filename_str, O_RDONLY));

  if (!file_handle) {
    return base::ErrStatus("Failed to read trace from disk: %s",
                           source_filename_str.c_str());
  }

  auto file_size_offset = lseek(*file_handle, 0, SEEK_END);

  if (file_size_offset <= 0) {
    return base::ErrStatus("Could not determine trace size (%s)",
                           source_filename_str.c_str());
  }

  lseek(*file_handle, 0, SEEK_SET);

  MappedFile page;
  page.size = static_cast<size_t>(file_size_offset);
  page.start_address = mmap(nullptr, page.size, PROT_READ, MAP_PRIVATE, *file_handle, 0);

  if (page.start_address == MAP_FAILED) {
    return base::ErrStatus("Failed to map pages for trace (%zu bytes)",
                           page.size);
  }

  trace_processor::TraceBlobView whole_view(
      trace_processor::TraceBlob::FromMmap(page.start_address, page.size));

  if (auto status = Collect(context, whole_view); !status.ok()) {
    return status;
  }

  if (auto status = Build(context); !status.ok()) {
    return status;
  }

  if (auto status = Transform(*context, whole_view, listener); !status.ok()) {
    return status;
  }

  return base::OkStatus();
}

base::Status TraceRedactor::Collect(
    Context* context,
    const trace_processor::TraceBlobView& view) const {
  // Mask, marking which collectors should be ran. When a collector no longer
  // needs to run, the value will be null.
  std::vector<const CollectPrimitive*> collectors;
  collectors.reserve(collectors_.size());

  for (const auto& collector : collectors_) {
    collectors.push_back(collector.get());
  }

  const Trace::Decoder trace_decoder(view.data(), view.length());

  for (auto packet_it = trace_decoder.packet(); packet_it; ++packet_it) {
    bool ran_collector = false;

    const TracePacket::Decoder packet(packet_it->as_bytes());

    for (size_t i = 0; i < collectors.size(); ++i) {
      if (collectors[i] == nullptr) {
        continue;
      }

      auto status = collectors[i]->Collect(packet, context);

      if (!status.ok()) {
        return status.status();
      }

      if (status.value() == Collecting::kStop) {
        collectors[i] = nullptr;
      }

      ran_collector = true;
    }

    // If all the collectors have found what they were looking for, then there
    // is no reason to continue through the trace.
    if (!ran_collector) {
      break;
    }
  }

  return base::OkStatus();
}

base::Status TraceRedactor::Build(Context* context) const {
  for (const auto& builder : builders_) {
    if (auto status = builder->Build(context); !status.ok()) {
      return status;
    }
  }

  return base::OkStatus();
}

base::Status TraceRedactor::Transform(
    const Context& context,
    const trace_processor::TraceBlobView& view,
    Listener* listener) const {
  const Trace::Decoder trace_decoder(view.data(), view.length());

  for (auto packet_it = trace_decoder.packet(); packet_it; ++packet_it) {
    const auto [data, size] = packet_it->as_string();

    protos::gen::TracePacket packet;
    packet.ParseFromArray(data, size);

    bool drop = false;

    for (const auto& transformer : transformers_) {
      auto status = transformer->Transform(context, &packet);

      if (!status.ok()) {
        return status.status();
      }

      drop = status.value() == Transforming::kDrop;
      if (drop) {
        break;
      }
    }

    // Let the listener handle empty buffers.
    if (listener) {
      if (drop) {
        listener->OnTransform("");
      } else {
        listener->OnTransform(packet.SerializeAsString());
      }
    }
  }

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
