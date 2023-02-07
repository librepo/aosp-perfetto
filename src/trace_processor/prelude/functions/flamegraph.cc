// Copyright (C) 2023 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and

#include "src/trace_processor/prelude/functions/flamegraph.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace_processor/flamegraph.pbzero.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {

namespace {

struct Node {
  uint64_t self_value = 0;
  std::unordered_map<std::string, Node> children;
};

void AppendString(const TraceStorage* storage,
                  StringId string_id,
                  std::vector<std::string>& out) {
  out.push_back(storage->GetString(string_id).ToStdString());
}

void AppendString(const TraceStorage* storage,
                  base::Optional<StringId> string_id,
                  std::vector<std::string>& out) {
  if (!string_id)
    return;
  AppendString(storage, *string_id, out);
}

void Serialize(const std::string& name,
               const Node& node,
               protos::pbzero::FlamegraphData::Node& proto_node) {
  proto_node.set_name(name);
  proto_node.add_self_values(node.self_value);
  for (const auto& child : node.children) {
    Serialize(child.first, child.second, *proto_node.add_children());
  }
}

}  // namespace

// static
base::Status GetTraceContentsFlamegraph::Run(Context* ctx,
                                             size_t,
                                             sqlite3_value**,
                                             SqlValue& result,
                                             Destructors& destructors) {
  Node root;
  auto it = ctx->storage->experimental_proto_content_table().IterateRows();
  for (; it; ++it) {
    auto row =
        ctx->storage->experimental_proto_path_table().FindById(it.path_id());
    std::vector<std::string> frame_names;
    while (row) {
      AppendString(ctx->storage, row->field_type(), frame_names);
      AppendString(ctx->storage, row->field_name(), frame_names);
      auto parent_id = row->parent_id();
      if (!parent_id) {
        row = base::nullopt;
      } else {
        row =
            ctx->storage->experimental_proto_path_table().FindById(*parent_id);
      }
    }

    if (frame_names.empty()) {
      frame_names.push_back("");
    }

    std::reverse(frame_names.begin(), frame_names.end());

    Node* current = &root;
    for (const std::string& name : frame_names) {
      current = &current->children[name];
    }
    current->self_value += static_cast<uint64_t>(it.total_size());
  }

  protozero::HeapBuffered<protos::pbzero::FlamegraphData> buffer;

  {
    auto* metric = buffer->add_metric();
    metric->set_display_name("Size");
    metric->set_unit(protos::pbzero::FlamegraphData::Metric::Unit::BYTES);
  }

  for (const auto& child : root.children) {
    Serialize(child.first, child.second, *buffer->add_root_nodes());
  }

  std::vector<uint8_t> data = buffer.SerializeAsArray();

  std::unique_ptr<uint8_t[], base::FreeDeleter> data_copy(
      static_cast<uint8_t*>(malloc(data.size())));
  memcpy(data_copy.get(), data.data(), data.size());

  result = SqlValue::Bytes(data_copy.release(), data.size());
  destructors.bytes_destructor = free;
  return base::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
