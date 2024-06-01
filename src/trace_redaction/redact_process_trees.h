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

#ifndef SRC_TRACE_REDACTION_REDACT_PROCESS_TREES_H_
#define SRC_TRACE_REDACTION_REDACT_PROCESS_TREES_H_

#include "perfetto/base/status.h"
#include "perfetto/protozero/field.h"
#include "src/trace_redaction/trace_redaction_framework.h"

#include "protos/perfetto/trace/ps/process_tree.pbzero.h"

namespace perfetto::trace_redaction {

template <class Decoder>
class ProcessTreeFilter {
 public:
  virtual ~ProcessTreeFilter() = default;
  virtual bool Filter(const Context& context,
                      uint64_t ts,
                      const Decoder& decoder) const = 0;
};

class ProcessTreeBuilder {
 public:
  virtual ~ProcessTreeBuilder();
  virtual base::Status Build(const Context& context,
                             protos::pbzero::ProcessTree* message) const = 0;
};

class ProcessTreeFilterAllowAll
    : public ProcessTreeFilter<protos::pbzero::ProcessTree::Process::Decoder>,
      public ProcessTreeFilter<protos::pbzero::ProcessTree::Thread::Decoder> {
  bool Filter(const Context& context,
              uint64_t ts,
              const protos::pbzero::ProcessTree::Process::Decoder& decoder)
      const override;
  bool Filter(const Context& context,
              uint64_t ts,
              const protos::pbzero::ProcessTree::Thread::Decoder& decoder)
      const override;
};

class ProcessTreeFilterConnectedToPackage
    : public ProcessTreeFilter<protos::pbzero::ProcessTree::Process::Decoder>,
      public ProcessTreeFilter<protos::pbzero::ProcessTree::Thread::Decoder> {
  bool Filter(const Context& context,
              uint64_t ts,
              const protos::pbzero::ProcessTree::Process::Decoder& decoder)
      const override;
  bool Filter(const Context& context,
              uint64_t ts,
              const protos::pbzero::ProcessTree::Thread::Decoder& decoder)
      const override;
};

class ProcessTreeDoNothing : public ProcessTreeBuilder {
 public:
  base::Status Build(const Context& context,
                     protos::pbzero::ProcessTree* message) const override;
};

class ProcessTreeCreateSynthThreads : public ProcessTreeBuilder {
 public:
  base::Status Build(const Context& context,
                     protos::pbzero::ProcessTree* message) const override;
};

// Removes threads and processes from the process tree based on whether or not
// they are connected to the target package.
class RedactProcessTrees : public TransformPrimitive {
 public:
  base::Status Transform(const Context& context,
                         std::string* packet) const override;

  template <class Modifier>
  void emplace_process_filter() {
    process_filter_ = std::make_unique<Modifier>();
  }

  template <class Modifier>
  void emplace_thread_filter() {
    thread_filter_ = std::make_unique<Modifier>();
  }

  template <class Builder>
  void emplace_builder() {
    builder_ = std::make_unique<Builder>();
  }

 private:
  base::Status OnProcessTree(const Context& context,
                             uint64_t ts,
                             protozero::ConstBytes bytes,
                             protos::pbzero::ProcessTree* message) const;

  base::Status OnProcess(const Context& context,
                         uint64_t ts,
                         protozero::Field field,
                         protos::pbzero::ProcessTree* message) const;

  base::Status OnThread(const Context& context,
                        uint64_t ts,
                        protozero::Field field,
                        protos::pbzero::ProcessTree* message) const;

  base::Status AppendSynthThreads(const Context& context,
                                  protos::pbzero::ProcessTree* message) const;

  std::unique_ptr<
      ProcessTreeFilter<protos::pbzero::ProcessTree::Process::Decoder>>
      process_filter_;
  std::unique_ptr<
      ProcessTreeFilter<protos::pbzero::ProcessTree::Thread::Decoder>>
      thread_filter_;
  std::unique_ptr<ProcessTreeBuilder> builder_;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_REDACT_PROCESS_TREES_H_
