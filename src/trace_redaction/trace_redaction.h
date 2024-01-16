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

#ifndef SRC_TRACE_REDACTION_TRACE_REDACTION_H_
#define SRC_TRACE_REDACTION_TRACE_REDACTION_H_

#include <sys/mman.h>
#include <string>

#include "framework/framework.h"
#include "perfetto/trace_processor/trace_blob_view.h"

namespace perfetto::trace_redaction {
class TraceRedaction {
 public:
  class Listener {
   public:
    virtual ~Listener();
    virtual void OnTransform(const std::string& buffer) = 0;
  };

  TraceRedaction();
  ~TraceRedaction();

  /**
   * Redact a trace. Returns the generated context if redaction was successful.
   */
  [[nodiscard]] base::StatusOr<Context> Redact(
      const std::string& source_filename,
      const std::string_view& package_name,
      Listener* listener);

  [[nodiscard]] std::vector<std::unique_ptr<CollectPrimitive>>* Collectors() {
    return &collectors_;
  }

  [[nodiscard]] std::vector<std::unique_ptr<BuildPrimitive>>* Builders() {
    return &builders_;
  }

  [[nodiscard]] std::vector<std::unique_ptr<TransformPrimitive>>*
  Transformers() {
    return &transformers_;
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
      const trace_processor::TraceBlobView& view,
      Listener* listener) const;

  std::vector<std::unique_ptr<CollectPrimitive>> collectors_;
  std::vector<std::unique_ptr<BuildPrimitive>> builders_;
  std::vector<std::unique_ptr<TransformPrimitive>> transformers_;

  // Track page and page size, to ensure they will be disposed properly.
  void* mem_map_pages = MAP_FAILED;
  size_t mem_map_pages_size = 0;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_TRACE_REDACTION_H_
