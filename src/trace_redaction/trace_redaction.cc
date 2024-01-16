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
#include <string>

#include "framework/build_primitive.h"
#include "framework/context.h"
#include "framework/transform_primitive.h"
#include "include/perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/trace_processor/trace_blob_view.h"

namespace perfetto::trace_redaction {

// TODO(vaage): The declaration should be moved to a public header.
class TraceRedaction {
 public:
  TraceRedaction() = default;
  ~TraceRedaction();

  /**
   * Redact a trace. Returns the generated context if redaction was successful.
   */
  [[nodiscard]] base::StatusOr<Context> Redact(
      const std::string& trace_filename,
      const std::string& package_name);

 private:
  /**
   * Runs oll builders across the view, building a context for the transform
   * primitives.
   */
  [[nodiscard]] base::Status BuildContext(
      Context* context,
      const trace_processor::TraceBlobView& view) const;

  /**
   * Runs all transforms over a single packet. If the packet (`buffer`) is not
   * empty after calling this, then it should be written to disk.
   */
  [[nodiscard]] base::Status TransformPacket(const Context& context,
                                             std::string* buffer) const;

  // TODO(vaage): Use flags to define which build primitives to use.
  std::vector<std::unique_ptr<BuildPrimitive>> builders_;

  // TODO(vaage): Use flags to define which transformations to use.
  std::vector<std::unique_ptr<TransformPrimitive>> transforms_;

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
    return perfetto::base::ErrStatus("Failed to read trace from disk.");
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

  auto buildStatus = BuildContext(&context, whole_view);
  if (!buildStatus.ok()) {
    return buildStatus;
  }

  protos::pbzero::Trace::Decoder trace_decoder(whole_view.data(),
                                               whole_view.size());

  std::string transform_buffer;

  for (auto it = trace_decoder.packet(); it; ++it) {
    auto packet = it->as_string();
    transform_buffer.assign(packet.data, packet.size);

    auto status = TransformPacket(context, &transform_buffer);
    if (!status.ok()) {
      return status;
    }
  }

  return {context};
}

base::Status TraceRedaction::BuildContext(
    Context* context,
    const trace_processor::TraceBlobView& view) const {
  // Builders run across the whole trace, making it easier to exit once they're
  // done.
  for (const auto& builder : builders_) {
    protos::pbzero::Trace::Decoder builder_decoder(view.data(), view.size());
    auto status = builder->Invoke(std::move(builder_decoder), context);

    if (!status.ok()) {
      return status;
    }
  }

  return base::OkStatus();
}

base::Status TraceRedaction::TransformPacket(const Context& context,
                                             std::string* buffer) const {
  for (const auto& transform : transforms_) {
    // Transforms are not expected to handle empty/dropped packets - stop
    // executing.
    if (buffer->empty()) {
      break;
    }

    auto status = transform->Invoke(context, buffer);

    if (!status.ok()) {
      return status;
    }
  }

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
