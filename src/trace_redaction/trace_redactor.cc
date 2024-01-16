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

#include "trace_redactor.h"

#include <sys/mman.h>
#include <unistd.h>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "framework.h"
#include "include/perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "protos/perfetto/trace/trace.pbzero.h"

namespace perfetto::trace_redaction {
namespace {

// Basic scoped objects (similar to base::ScopedResource) to make sure page
// resources are cleaned-up.
struct Page {
  void* page;
  size_t size;

  Page() : page(MAP_FAILED), size(0) {}

  ~Page() {
    if (page != MAP_FAILED) {
      munmap(page, size);
    }
  }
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

  Page page;
  page.size = static_cast<size_t>(file_size_offset);
  page.page = mmap(nullptr, page.size, PROT_READ, MAP_PRIVATE, *file_handle, 0);

  if (page.page == MAP_FAILED) {
    return base::ErrStatus("Failed to map pages for trace (%zu bytes)",
                           page.size);
  }

  trace_processor::TraceBlobView whole_view(
      trace_processor::TraceBlob::FromMmap(page.page, page.size));

  if (auto status = Collect(context, whole_view); !status.ok()) {
    return status;
  }

  if (auto status = Build(context); !status.ok()) {
    return status;
  }

  // Transform must start reading from the start.
  lseek(*file_handle, 0, SEEK_SET);

  if (auto status = Transform(*context, whole_view, listener); !status.ok()) {
    return status;
  }

  return base::OkStatus();
}

base::Status TraceRedactor::Collect(
    Context* context,
    const trace_processor::TraceBlobView& view) const {
  // Use double buffer to make it easier to drop primitive that don't need to
  // run anymore.
  std::vector<CollectPrimitive*> double_buffer_front;
  std::vector<CollectPrimitive*> double_buffer_back;

  double_buffer_front.reserve(collectors_.size());

  for (const auto& collector : collectors_) {
    double_buffer_front.push_back(collector.get());
  }

  const protos::pbzero::Trace_Decoder trace_decoder(view.data(), view.length());

  for (auto packet_it = trace_decoder.packet(); packet_it; ++packet_it) {
    // If all the collectors have found what they were looking for, then there
    // is no reason to continue through the trace.
    if (double_buffer_front.empty()) {
      return base::OkStatus();
    }

    const protos::pbzero::TracePacket_Decoder packet(packet_it->as_bytes());

    for (const auto& collector : double_buffer_front) {
      auto status = collector->Invoke(packet, context);

      if (!status.ok()) {
        return status.status();
      }

      if (status.value() == Collecting::kContinue) {
        double_buffer_back.push_back(collector);
      }
    }

    // The back buffer will contain all collectors needed to continue exuecting.
    // Move them to the front buffer so they will move onto the next packet.
    double_buffer_front.clear();
    double_buffer_front.swap(double_buffer_back);
  }

  return base::OkStatus();
}

base::Status TraceRedactor::Build(Context* context) const {
  for (const auto& builder : builders_) {
    if (auto status = builder->Invoke(context); !status.ok()) {
      return status;
    }
  }

  return base::OkStatus();
}

base::Status TraceRedactor::Transform(
    const Context& context,
    const trace_processor::TraceBlobView& view,
    Listener* listener) const {
  const protos::pbzero::Trace_Decoder trace_decoder(view.data(), view.length());

  std::string buffer;

  for (auto packet_it = trace_decoder.packet(); packet_it; ++packet_it) {
    const auto [data, size] = packet_it->as_string();
    buffer.assign(data, size);

    for (const auto& transformer : transformers_) {
      if (auto status = transformer->Invoke(context, &buffer); !status.ok()) {
        return status;
      }

      // If the buffer is empty, it means that a transformer has removed the
      // packet.
      if (buffer.empty()) {
        break;
      }
    }

    // Let the listener handle empty buffers.
    if (listener) {
      listener->OnTransform(buffer);
    }
  }

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
