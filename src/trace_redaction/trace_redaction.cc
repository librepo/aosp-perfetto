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

#include <sys/mman.h>
#include <unistd.h>

#include <cstddef>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "framework/framework.h"
#include "include/perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "protos/perfetto/trace/trace.pbzero.h"

namespace perfetto::trace_redaction {

// TODO(vaage): The declaration should be moved to a public header.
// TODO(vaage): Use flags to define which primitives to use.
class TraceRedaction {
 public:
  TraceRedaction() = default;
  ~TraceRedaction();

  /**
   * Redact a trace. Returns the generated context if redaction was successful.
   */
  [[nodiscard]] base::StatusOr<Context> Redact(
      const std::string& source_filename,
      const std::string& package_name);

  [[nodiscard]] const std::vector<std::unique_ptr<CollectPrimitive>>&
  collectors() {
    return collectors_;
  }

  [[nodiscard]] const std::vector<std::unique_ptr<BuildPrimitive>>& builders() {
    return builders_;
  }

  [[nodiscard]] const std::vector<std::unique_ptr<TransformPrimitive>>&
  transformers() {
    return transformers_;
  }

 private:
  /**
   * Run each collectors over each trace packet.
   */
  [[nodiscard]] base::Status Collect(
      Context* context,
      const trace_processor::TraceBlobView& view) const;

  /**
   * Run each builder on the context.
   */
  [[nodiscard]] base::Status Build(Context* context) const;

  /**
   * Run each transformer over each trace packet.
   */
  [[nodiscard]] base::Status Transform(
      const Context& context,
      const trace_processor::TraceBlobView& view) const;

  std::vector<std::unique_ptr<CollectPrimitive>> collectors_;
  std::vector<std::unique_ptr<BuildPrimitive>> builders_;
  std::vector<std::unique_ptr<TransformPrimitive>> transformers_;

  // Track page and page size, to ensure they will be disposed properly.
  void* mem_map_pages = MAP_FAILED;
  size_t mem_map_pages_size = 0;
};

TraceRedaction::~TraceRedaction() {
  if (mem_map_pages != MAP_FAILED) {
    munmap(mem_map_pages, mem_map_pages_size);

    mem_map_pages = MAP_FAILED;
    mem_map_pages_size = 0;
  }
}

base::StatusOr<Context> TraceRedaction::Redact(
    const std::string& source_filename,
    const std::string& package_name) {
  base::ScopedFile file_handle(base::OpenFile(source_filename, O_RDONLY));

  if (!file_handle) {
    return base::ErrStatus("Failed to read trace from disk.");
  }

  auto file_size_offset = lseek(*file_handle, 0, SEEK_END);

  if (file_size_offset < 0) {
    return base::ErrStatus("Could not determine trace size (%s)",
                           source_filename.c_str());
  }

  lseek(*file_handle, 0, SEEK_SET);

  mem_map_pages = mmap(nullptr, mem_map_pages_size, PROT_READ, MAP_PRIVATE,
                       *file_handle, 0);

  if (mem_map_pages == MAP_FAILED) {
    return base::ErrStatus("Failed to map pages for trace.");
  }

  mem_map_pages_size = static_cast<size_t>(file_size_offset);

  trace_processor::TraceBlobView whole_view(
      trace_processor::TraceBlob::FromMmap(mem_map_pages, mem_map_pages_size));

  Context context;
  context.package_name = package_name;

  if (auto status = Collect(&context, whole_view); !status.ok()) {
    return status;
  }

  if (auto status = Build(&context); !status.ok()) {
    return status;
  }

  if (auto status = Transform(context, whole_view); !status.ok()) {
    return status;
  }

  return {context};
}

base::Status TraceRedaction::Collect(
    Context* context,
    const trace_processor::TraceBlobView& view) const {
  // Use double buffer to make it easier to drop primitive that don't need to
  // run anymore.
  std::vector<CollectPrimitive*> double_buffer_front;
  std::vector<CollectPrimitive*> double_buffer_back;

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

      if (status.value()) {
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

base::Status TraceRedaction::Build(Context* context) const {
  for (const auto& builder : builders_) {
    if (auto status = builder->Invoke(context); !status.ok()) {
      return status;
    }
  }

  return base::OkStatus();
}

base::Status TraceRedaction::Transform(
    const Context& context,
    const trace_processor::TraceBlobView& view) const {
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

    if (buffer.empty()) {
      // TODO(vaage): Write the packet to disk.
    }
  }

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
