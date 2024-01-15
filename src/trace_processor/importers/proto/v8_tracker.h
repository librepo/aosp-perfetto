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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_TRACKER_H_

#include <cstddef>
#include <cstdint>
#include <memory>

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/hash.h"
#include "perfetto/protozero/field.h"
#include "protos/perfetto/trace/chrome/v8.pbzero.h"
#include "src/trace_processor/importers/proto/jit_tracker.h"
#include "src/trace_processor/tables/v8_tables_py.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

class TraceStorage;

// Keeps track of V8 related objects.
class V8Tracker : public Destructible {
 public:
  static V8Tracker* GetOrCreate(TraceProcessorContext* context) {
    if (!context->v8_tracker) {
      context->v8_tracker.reset(new V8Tracker(context));
    }
    return static_cast<V8Tracker*>(context->v8_tracker.get());
  }

  ~V8Tracker() override;

  std::optional<tables::V8IsolateTable::Id> InternIsolate(
      protozero::ConstBytes bytes);
  tables::V8JsScriptTable::Id InternJsScript(
      protozero::ConstBytes bytes,
      tables::V8IsolateTable::Id isolate_id);
  tables::V8WasmScriptTable::Id InternWasmScript(
      protozero::ConstBytes bytes,
      tables::V8IsolateTable::Id isolate_id);
  tables::V8JsFunctionTable::Id InternJsFunction(
      protozero::ConstBytes bytes,
      StringId name,
      tables::V8JsScriptTable::Id script_id);

  void AddJsCode(int64_t timestamp,
                 UniqueTid utid,
                 tables::V8IsolateTable::Id isolate_id,
                 tables::V8JsFunctionTable::Id function_id,
                 const protos::pbzero::V8JsCode::Decoder& code);

  void AddInternalCode(int64_t timestamp,
                       UniqueTid utid,
                       tables::V8IsolateTable::Id v8_isolate_id,
                       const protos::pbzero::V8InternalCode::Decoder& code);

  void AddWasmCode(int64_t timestamp,
                   UniqueTid utid,
                   tables::V8IsolateTable::Id isolate_id,
                   tables::V8WasmScriptTable::Id script_id,
                   const protos::pbzero::V8WasmCode::Decoder& code);

  void AddRegExpCode(int64_t timestamp,
                     UniqueTid utid,
                     tables::V8IsolateTable::Id v8_isolate_id,
                     const protos::pbzero::V8RegExpCode::Decoder& code);

 private:
  template <typename CodeTable,
            typename FrameTable,
            FrameTable* (TraceStorage::*mutable_frame_table_getter)()>
  class FrameListenerTemplate : public JitCache::FrameListener {
   public:
    explicit FrameListenerTemplate(TraceProcessorContext* context)
        : context_(*context) {}
    ~FrameListenerTemplate() override = default;
    void OnFrameCreated(tables::JitCodeTable::Id jit_code_id,
                        tables::StackProfileFrameTable::Id frame_id) override {
      auto* id = code_mappings_.Find(jit_code_id);
      PERFETTO_CHECK(id);
      (context_.storage.get()->*mutable_frame_table_getter)()->Insert(
          {frame_id, *id});
    }

    void AddCodeMapping(tables::JitCodeTable::Id jit_code_id,
                        typename CodeTable::Id v8_code_id) {
      PERFETTO_CHECK(code_mappings_.Insert(jit_code_id, v8_code_id).second);
    }

   private:
    TraceProcessorContext& context_;
    base::FlatHashMap<tables::JitCodeTable::Id, typename CodeTable::Id>
        code_mappings_;
  };

  using JsFrameListener =
      FrameListenerTemplate<tables::V8JsCodeTable,
                            tables::V8JsFrameTable,
                            &TraceStorage::mutable_v8_js_frame_table>;
  using InternalFrameListener =
      FrameListenerTemplate<tables::V8InternalCodeTable,
                            tables::V8InternalFrameTable,
                            &TraceStorage::mutable_v8_internal_frame_table>;
  using WasmFrameListener =
      FrameListenerTemplate<tables::V8WasmCodeTable,
                            tables::V8WasmFrameTable,
                            &TraceStorage::mutable_v8_wasm_frame_table>;
  using RegexpFrameListener =
      FrameListenerTemplate<tables::V8RegexpCodeTable,
                            tables::V8RegexpFrameTable,
                            &TraceStorage::mutable_v8_regexp_frame_table>;

  struct Isolate {
    JitCache* jit_cache;
  };

  explicit V8Tracker(TraceProcessorContext* context);

  StringId InternV8String(const protos::pbzero::V8String::Decoder& v8_string);

  tables::V8IsolateTable::ConstRowReference InsertIsolate(
      const protos::pbzero::InternedV8Isolate::Decoder& isolate);

  std::optional<tables::V8IsolateTable::Id> CreateIsolate(
      const protos::pbzero::InternedV8Isolate::Decoder& isolate);

  TraceProcessorContext& context_;
  base::FlatHashMap<tables::V8IsolateTable::Id, Isolate> isolates_;
  JsFrameListener js_frame_listener_;
  InternalFrameListener internal_frame_listener_;
  WasmFrameListener wasm_frame_listener_;
  RegexpFrameListener regexp_frame_listener_;

  struct IsolateKey {
    struct Hasher {
      size_t operator()(const IsolateKey& v) const {
        return base::Hasher::Combine(v.upid, v.isolate_id);
      }
    };

    bool operator==(const IsolateKey& other) const {
      return upid == other.upid && isolate_id == other.isolate_id;
    }

    bool operator!=(const IsolateKey& other) const { return !(*this == other); }
    UniquePid upid;
    int32_t isolate_id;
  };

  base::FlatHashMap<IsolateKey, tables::V8IsolateTable::Id, IsolateKey::Hasher>
      isolate_index_;

  struct ScriptIndexHash {
    size_t operator()(
        const std::pair<tables::V8IsolateTable::Id, int32_t>& v) const {
      return base::Hasher::Combine(v.first.value, v.second);
    }
  };
  base::FlatHashMap<std::pair<tables::V8IsolateTable::Id, int32_t>,
                    tables::V8JsScriptTable::Id,
                    ScriptIndexHash>
      js_script_index_;
  base::FlatHashMap<std::pair<tables::V8IsolateTable::Id, int32_t>,
                    tables::V8WasmScriptTable::Id,
                    ScriptIndexHash>
      wasm_script_index_;

  struct JsFunctionHash {
    size_t operator()(const tables::V8JsFunctionTable::Row& v) const {
      return base::Hasher::Combine(v.name.raw_id(), v.v8_js_script_id.value,
                                   v.is_toplevel, v.kind.raw_id(),
                                   v.line.value_or(0), v.column.value_or(0));
    }
  };
  base::FlatHashMap<tables::V8JsFunctionTable::Row,
                    tables::V8JsFunctionTable::Id,
                    JsFunctionHash>
      js_function_index_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_TRACKER_H_
