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

#include "src/traceconv/trace_to_firefox.h"

#include <cstdint>
#include <istream>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "buildtools/jsoncpp/include/json/forwards.h"
#include "buildtools/jsoncpp/include/json/value.h"
#include "buildtools/jsoncpp/include/json/writer.h"
#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/hash.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/trace_processor.h"
#include "src/trace_processor/util/status_macros.h"
#include "src/traceconv/utils.h"

namespace perfetto {
namespace trace_to_text {
namespace {

using IndexIntoCategoryList = Json::ArrayIndex;

// Schema for a Firefox Profile can be found here
// https://github.com/firefox-devtools/profiler/blob/main/src/types/profile.js
class JsonUtils {
 public:
  static constexpr IndexIntoCategoryList kDefaultCategory = 0;
  static constexpr IndexIntoCategoryList kDefaultSubcategory = 0;

  explicit JsonUtils(trace_processor::TraceProcessor* tp) : tp_(*tp) {}

  Json::Value CreateProfile() const {
    Json::Value profile(Json::objectValue);
    profile["meta"] = CreateProfileMeta();
    profile["libs"] = Json::Value(Json::arrayValue);
    // pages?: PageList,
    // counters?: Counter[],
    // profilerOverhead?: ProfilerOverhead[],
    profile["threads"] = Json::Value(Json::arrayValue);
    // profilingLog?: ProfilingLog,
    // profileGatheringLog?: ProfilingLog,
    return profile;
  }

  base::StatusOr<Json::Value> CreateThread(int64_t utid) {
    auto query =
        "SELECT t.tid, t.name, p.pid, p.name FROM thread AS t "
        "LEFT JOIN process AS p WHERE t.id = " +
        std::to_string(utid);
    auto it = tp_.ExecuteQuery(query);
    PERFETTO_CHECK(it.Next() || !it.Status().ok());
    RETURN_IF_ERROR(it.Status());

    std::string tid = std::to_string(it.Get(0).AsLong());
    std::string thread_name = it.Get(1).is_null() ? "" : it.Get(1).AsString();
    std::string pid = it.Get(2).is_null() ? std::string()
                                          : std::to_string(it.Get(2).AsLong());
    std::string process_name = it.Get(3).is_null() ? "" : it.Get(3).AsString();

    Json::Value thread(Json::objectValue);

    thread["processType"] = "default";
    // processStartupTime: Milliseconds,
    // processShutdownTime: Milliseconds | null,
    // registerTime: Milliseconds,
    // unregisterTime: Milliseconds | null,
    // pausedRanges: PausedRange[],
    // showMarkersInTimeline?: boolean,
    thread["name"] = thread_name;
    thread["isMainThread"] = false;
    //'eTLD+1'?: string,
    thread["processName"] = process_name;
    thread["isJsTracer"] = false;
    thread["pid"] = pid;
    thread["tid"] = tid;
    thread["samples"] = CreateSamplesTable();
    // jsAllocations?: JsAllocationsTable,
    // nativeAllocations?: NativeAllocationsTable,
    thread["markers"] = CreateRawMarkerTable();
    thread["stackTable"] = CreateStackTable();
    thread["frameTable"] = CreateFrameTable();

    thread["stringArray"] = Json::Value(Json::arrayValue);
    thread["funcTable"] = CreateFuncTable();
    thread["resourceTable"] = CreateResourceTable();
    thread["nativeSymbols"] = CreateNativeSymbolTable();
    // jsTracer?: JsTracerTable,
    //  isPrivateBrowsing?: boolean,
    // userContextId?: number,

    return thread;
  }

 private:
  Json::Value CreateCategoriesList() const {
    Json::Value categories_list(Json::arrayValue);

    Json::Value& default_category = categories_list[kDefaultCategory];
    default_category["name"] = "Other";
    default_category["color"] = "grey";
    Json::Value& default_subcategories = default_category["subcategories"];
    default_subcategories[kDefaultSubcategory] = "Other";

    return categories_list;
  }

  Json::Value CreateProfileMeta() const {
    Json::Value meta(Json::objectValue);
    meta["interval"] = 1;
    meta["startTime"] = 0;
    // endTime?: Milliseconds,
    // profilingStartTime?: Milliseconds,
    // profilingEndTime?: Milliseconds,
    meta["processType:"] = 0;  // Default
    // extensions?: ExtensionTable,
    meta["categories"] = CreateCategoriesList();
    meta["product"] = "TODO";
    meta["stackwalk"] = 1;
    // debug?: boolean,
    meta["version"] = 29;                     // Taken from a generated profile
    meta["preprocessedProfileVersion"] = 48;  // Taken from a generated profile
    // abi?: string,
    // misc?: string,
    // oscpu?: string,
    // mainMemory?: Bytes,
    // platform?:
    // toolkit?: 'gtk' | 'gtk3' | 'windows' | 'cocoa' | 'android' | string,
    // appBuildID?: string,
    // arguments?: string,
    // sourceURL?: string,
    // physicalCPUs?: number,
    // logicalCPUs?: number,
    // CPUName?: string,
    // symbolicated?: boolean,
    // symbolicationNotSupported?: boolean,
    // updateChannel?:
    // visualMetrics?: VisualMetrics,
    // configuration?: ProfilerConfiguration,
    meta["markerSchema"] = Json::Value(Json::arrayValue);
    meta["sampleUnits"] = CreateSampleUnits();
    // device?: string,
    meta["importedFrom"] = "perfetto";
    // usesOnlyOneStackType?: boolean,
    // doesNotUseFrameImplementation?: boolean,
    // sourceCodeIsNotOnSearchfox?: boolean,
    // extra?: ExtraProfileInfoSection[],
    // initialVisibleThreads?: ThreadIndex[],
    // initialSelectedThreads?: ThreadIndex[],
    // keepProfileThreadOrder?: boolean,
    // gramsOfCO2ePerKWh?: number,
    return meta;
  }

  Json::Value CreateSampleUnits() const {
    Json::Value units{Json::objectValue};
    units["time"] = "ms";
    units["eventDelay"] = "ms";
    units["threadCPUDelta"] = "µs";
    return units;
  }

  Json::Value CreateSamplesTable() const {
    Json::Value samples_table{Json::objectValue};
    // Array<IndexIntoStackTable | null>
    samples_table["stack"] = Json::Value(Json::arrayValue);
    // Milliseconds[]
    samples_table["time"] = Json::Value(Json::arrayValue);
    // null | number[]
    samples_table["weight"] = Json::Value();
    // 'samples' | 'tracing-ms' | 'bytes'
    samples_table["weightType"] = "samples";

    // threadCPUDelta?: Array<number | null>,
    // threadId?: Tid[],

    // number
    samples_table["length"] = 0;
    return samples_table;
  }

  Json::Value CreateRawMarkerTable() const {
    Json::Value table{Json::objectValue};
    // Array<MarkerPayload | null>
    table["data"] = Json::Value(Json::arrayValue);
    // IndexIntoStringTable[]
    table["name"] = Json::Value(Json::arrayValue);
    // Array<number | null>
    table["startTime"] = Json::Value(Json::arrayValue);
    // Array<number | null>
    table["endTime"] = Json::Value(Json::arrayValue);
    // MarkerPhase[]
    table["phase"] = Json::Value(Json::arrayValue);
    // IndexIntoCategoryList[]
    table["category"] = Json::Value(Json::arrayValue);
    // threadId?: Tid[],
    // number
    table["length"] = 0;
    return table;
  }

  Json::Value CreateFuncTable() const {
    Json::Value func(Json::objectValue);

    // Array<IndexIntoStringTable>
    func["name"] = Json::Value(Json::arrayValue);
    // Array<boolean>
    func["isJS"] = Json::Value(Json::arrayValue);
    // Array<boolean>
    func["relevantForJS"] = Json::Value(Json::arrayValue);
    // Array<IndexIntoResourceTable | -1>
    func["resource"] = Json::Value(Json::arrayValue);
    // Array<IndexIntoStringTable | null>
    func["fileName"] = Json::Value(Json::arrayValue);
    // Array<number | null>
    func["lineNumber"] = Json::Value(Json::arrayValue);
    // Array<number | null>
    func["columnNumber"] = Json::Value(Json::arrayValue);
    // number
    func["length"] = 0;

    return func;
  }

  Json::Value CreateResourceTable() {
    Json::Value resource{Json::objectValue};
    // Array<IndexIntoLibs | null>
    resource["lib"] = Json::Value(Json::arrayValue);
    // Array<IndexIntoStringTable>
    resource["name"] = Json::Value(Json::arrayValue);
    // Array<IndexIntoStringTable | null>
    resource["host"] = Json::Value(Json::arrayValue);
    // resourceTypeEnum[]
    resource["type"] = Json::Value(Json::arrayValue);
    // number
    resource["length"] = 0;

    return resource;
  }

  Json::Value CreateNativeSymbolTable() const {
    Json::Value symbol(Json::objectValue);
    // Array<IndexIntoLibs>
    symbol["libIndex"] = Json::Value(Json::arrayValue);
    // Array<Address>
    symbol["address"] = Json::Value(Json::arrayValue);
    // Array<IndexIntoStringTable>
    symbol["name"] = Json::Value(Json::arrayValue);
    // Array<Bytes | null>
    symbol["functionSize"] = Json::Value(Json::arrayValue);
    // number
    symbol["length"] = 0;

    return symbol;
  }

  Json::Value CreateFrameTable() {
    Json::Value frame(Json::objectValue);
    // Array<Address | -1>
    frame["address"] = Json::Value(Json::arrayValue);
    // number[]
    frame["inlineDepth"] = Json::Value(Json::arrayValue);
    // (IndexIntoCategoryList | null)[]
    frame["category"] = Json::Value(Json::arrayValue);
    // (IndexIntoSubcategoryListForCategory | null)[]
    frame["subcategory"] = Json::Value(Json::arrayValue);
    // IndexIntoFuncTable[]
    frame["func"] = Json::Value(Json::arrayValue);
    // (IndexIntoNativeSymbolTable | null)[]
    frame["nativeSymbol"] = Json::Value(Json::arrayValue);
    // (InnerWindowID | null)[]
    frame["innerWindowID"] = Json::Value(Json::arrayValue);
    //  (IndexIntoStringTable | null)[]
    frame["implementation"] = Json::Value(Json::arrayValue);
    // (number | null)[]
    frame["line"] = Json::Value(Json::arrayValue);
    // (number | null)[]
    frame["column"] = Json::Value(Json::arrayValue);
    // number
    frame["length"] = 0;

    return frame;
  }

  Json::Value CreateStackTable() {
    Json::Value stack(Json::objectValue);
    // IndexIntoFrameTable[]
    stack["frame"] = Json::Value(Json::arrayValue);
    // IndexIntoCategoryList[]
    stack["category"] = Json::Value(Json::arrayValue);
    // IndexIntoSubcategoryListForCategory[]
    stack["subcategory"] = Json::Value(Json::arrayValue);
    // Array<IndexIntoStackTable | null>
    stack["prefix"] = Json::Value(Json::arrayValue);
    // number
    stack["length"] = 0;
    return stack;
  }

  trace_processor::TraceProcessor& tp_;
};

using IndexIntoFrameTable = size_t;
using IndexIntoStackTable = size_t;
using IndexIntoFuncTable = size_t;
using IndexIntoStringTable = size_t;

class StringTable {
 public:
  explicit StringTable(Json::Value* string_array)
      : string_array_(*string_array) {}

  IndexIntoStringTable InternString(const std::string& str) {
    if (auto it = interned_strings_.Find(str); it) {
      return *it;
    }

    auto index = string_array_.size();
    string_array_.append(str);

    interned_strings_.Insert(str, index);
    return index;
  }

 private:
  Json::Value& string_array_;
  base::FlatHashMap<std::string, IndexIntoStringTable> interned_strings_;
};

class FuncTable {
 public:
  FuncTable(StringTable* string_table, Json::Value* dest)
      : string_table_(*string_table) {
    auto& func = *dest;
    name_ = &func["name"];
    is_js_ = &func["isJS"];
    relevant_for_js_ = &func["relevantForJS"];
    resource_ = &func["resource"];
    file_name_ = &func["fileName"];
    line_number_ = &func["lineNumber"];
    column_number_ = &func["columnNumber"];
    length_ = &func["length"];
  }

  IndexIntoFuncTable InternFunc(const std::string& name) {
    if (auto it = interned_functions_.Find(name); it) {
      return *it;
    }

    auto index = AddFunc(string_table_.InternString(name));
    interned_functions_.Insert(name, index);
    return index;
  }

 private:
  IndexIntoFuncTable AddFunc(IndexIntoStringTable name) {
    name_->append(name);
    is_js_->append(false);
    relevant_for_js_->append(false);
    resource_->append(-1);
    file_name_->append(Json::Value());
    line_number_->append(Json::Value());
    column_number_->append(Json::Value());
    *length_ = name_->size();
    return name_->size() - 1;
  }

  StringTable& string_table_;
  Json::Value* name_;
  Json::Value* is_js_;
  Json::Value* relevant_for_js_;
  Json::Value* resource_;
  Json::Value* file_name_;
  Json::Value* line_number_;
  Json::Value* column_number_;
  Json::Value* length_;
  base::FlatHashMap<std::string, IndexIntoFuncTable> interned_functions_;
};

class FrameTable {
 public:
  FrameTable(FuncTable* func_table, Json::Value* dest)
      : func_table_(*func_table) {
    auto& frame = *dest;

    frame = Json::Value(Json::objectValue);
    address_ = &frame["address"];
    inline_depth_ = &frame["inlineDepth"];
    category_ = &frame["category"];
    subcategory_ = &frame["subcategory"];
    func_ = &frame["func"];
    native_symbol_ = &frame["nativeSymbol"];
    inner_window_id_ = &frame["innerWindowID"];
    implementation_ = &frame["implementation"];
    line_ = &frame["line"];
    column_ = &frame["column"];
    length_ = &frame["length"];
  }

  IndexIntoFrameTable InternFrame(int64_t frame_id,
                                  int64_t inline_depth,
                                  uint64_t address,
                                  const std::string& name) {
    Key key{frame_id, inline_depth};
    if (auto it = interned_frames_.Find(key); it) {
      return *it;
    }

    auto index = AddFrame(address, func_table_.InternFunc(name));
    interned_frames_.Insert(key, index);
    return index;
  }

 private:
  IndexIntoFrameTable AddFrame(uint64_t address, IndexIntoFuncTable func) {
    address_->append(address);
    inline_depth_->append(0);
    category_->append(JsonUtils::kDefaultCategory);
    subcategory_->append(JsonUtils::kDefaultSubcategory);
    func_->append(func);
    native_symbol_->append(Json::Value());
    inner_window_id_->append(Json::Value());
    implementation_->append(Json::Value());
    line_->append(Json::Value());
    column_->append(Json::Value());
    *length_ = address_->size();
    return address_->size() - 1;
  }

  FuncTable& func_table_;
  struct Key {
    int64_t frame_id;
    int64_t inline_depth;

    bool operator==(const Key& o) const {
      return frame_id == o.frame_id && inline_depth == o.inline_depth;
    }

    struct Hasher {
      size_t operator()(const Key& o) const {
        return static_cast<size_t>(
            base::Hasher::Combine(o.frame_id, o.inline_depth));
      }
    };
  };
  base::FlatHashMap<Key, IndexIntoFrameTable, Key::Hasher> interned_frames_;
  Json::Value* address_;
  Json::Value* inline_depth_;
  Json::Value* category_;
  Json::Value* subcategory_;
  Json::Value* func_;
  Json::Value* native_symbol_;
  Json::Value* inner_window_id_;
  Json::Value* implementation_;
  Json::Value* line_;
  Json::Value* column_;
  Json::Value* length_;
};

class StackTable {
 public:
  explicit StackTable(trace_processor::TraceProcessor* tp,
                      FrameTable* frame_table,
                      Json::Value* dest)
      : tp_(*tp), frame_table_(*frame_table) {
    auto& stack = *dest;
    stack = Json::Value(Json::objectValue);
    frame_ = &stack["frame"];
    category_ = &stack["category"];
    subcategory_ = &stack["subcategory"];
    prefix_ = &stack["prefix"];
    length_ = &stack["length"];
  }

  base::StatusOr<Json::Value> InternCallsite(
      trace_processor::SqlValue callsite_id) {
    if (callsite_id.is_null()) {
      return Json::Value();
    }

    if (auto it = interned_stacks_.Find(callsite_id.AsLong()); it) {
      return Json::Value(*it);
    }

    auto query = R"(
      SELECT
        frame_id,
        parent_id,
        f.rel_pc,
        COALESCE(s.name, f.name),
        RANK() OVER (ORDER BY s.id DESC) - 1
      FROM
        STACK_PROFILE_CALLSITE AS c,
        STACK_PROFILE_FRAME f 
          ON c.frame_id = f.id 
        LEFT JOIN STACK_PROFILE_SYMBOL AS s
          USING(symbol_set_id) WHERE c.id =)" +
                 std::to_string(callsite_id.AsLong()) + " ORDER BY s.id DESC";
    auto it = tp_.ExecuteQuery(query);
    PERFETTO_CHECK(it.Next() || !it.Status().ok());
    RETURN_IF_ERROR(it.Status());
    auto parent = InternCallsite(it.Get(1));
    if (!parent.ok()) {
      return parent.status();
    }

    do {
      auto frame = frame_table_.InternFrame(
          it.Get(0).AsLong(), it.Get(4).AsLong(),
          static_cast<uint64_t>(it.Get(2).AsLong()), it.Get(3).AsString());
      auto index = AddStack(frame, *parent);
      interned_stacks_.Insert(callsite_id.AsLong(), index);
      parent = Json::Value(index);

    } while (it.Next());

    return parent;
  }

 private:
  IndexIntoStackTable AddStack(IndexIntoFrameTable frame,
                               Json::Value parent_stack) {
    frame_->append(frame);
    category_->append(JsonUtils::kDefaultCategory);
    subcategory_->append(JsonUtils::kDefaultSubcategory);
    prefix_->append(parent_stack);
    *length_ = frame_->size();
    return frame_->size() - 1;
  }

 private:
  trace_processor::TraceProcessor& tp_;
  FrameTable& frame_table_;
  Json::Value* frame_;
  Json::Value* category_;
  Json::Value* subcategory_;
  Json::Value* prefix_;
  Json::Value* length_;
  base::FlatHashMap<int64_t, IndexIntoStackTable> interned_stacks_;
};

class SamplesTable {
 public:
  SamplesTable(trace_processor::TraceProcessor* tp,
               StackTable* stack_table,
               Json::Value* samples_table)
      : tp_(*tp),
        stack_table_(*stack_table),
        stack_((*samples_table)["stack"]),
        time_((*samples_table)["time"]),
        length_((*samples_table)["length"]) {}

  base::Status AddSamplesForThread(int64_t utid) {
    auto query =
        std::string("SELECT ts, callsite_id FROM perf_sample WHERE utid = ") +
        std::to_string(utid);
    auto it = tp_.ExecuteQuery(query);

    while (it.Next()) {
      auto stack_id = stack_table_.InternCallsite(it.Get(1));
      if (!stack_id.ok()) {
        return stack_id.status();
      }
      stack_.append(std::move(*stack_id));
      time_.append(
          static_cast<double>(static_cast<uint64_t>(it.Get(0).AsLong())) / 1e6);
    }
    length_ = stack_.size();
    return base::OkStatus();
  }

 private:
  trace_processor::TraceProcessor& tp_;
  StackTable& stack_table_;
  Json::Value& stack_;
  Json::Value& time_;
  Json::Value& length_;
};

std::unique_ptr<trace_processor::TraceProcessor> LoadTrace(
    std::istream* input) {
  trace_processor::Config config;
  std::unique_ptr<trace_processor::TraceProcessor> tp =
      trace_processor::TraceProcessor::CreateInstance(config);

  if (!ReadTraceUnfinalized(tp.get(), input)) {
    return nullptr;
  }
  tp->Flush();
  tp->NotifyEndOfFile();
  return tp;
}

base::StatusOr<Json::Value> CreateThread(trace_processor::TraceProcessor* tp,
                                         int64_t utid) {
  base::StatusOr<Json::Value> thread = JsonUtils(tp).CreateThread(utid);
  if (!thread.ok()) {
    return thread.status();
  }

  StringTable string_table(&(*thread)["stringArray"]);
  FuncTable func_table(&string_table, &(*thread)["funcTable"]);
  FrameTable frame_table(&func_table, &(*thread)["frameTable"]);
  StackTable stack_table(tp, &frame_table, &(*thread)["stackTable"]);
  SamplesTable samples_table(tp, &stack_table, &(*thread)["samples"]);

  RETURN_IF_ERROR(samples_table.AddSamplesForThread(utid));

  return *thread;
}

base::Status AppendThreads(trace_processor::TraceProcessor* tp,
                           Json::Value& threads) {
  auto it = tp->ExecuteQuery("SELECT DISTINCT UTID FROM PERF_SAMPLE;");

  while (it.Next()) {
    base::StatusOr<Json::Value> thread = CreateThread(tp, it.Get(0).AsLong());
    if (!thread.ok()) {
      return thread.status();
    }
    threads.append(std::move(*thread));
  }

  return it.Status();
}

base::Status ExportFirefoxProfile(trace_processor::TraceProcessor* tp,
                                  std::ostream* output) {
  Json::Value profile = JsonUtils(tp).CreateProfile();
  RETURN_IF_ERROR(AppendThreads(tp, profile["threads"]));
  Json::StreamWriterBuilder builder;
  std::unique_ptr<Json::StreamWriter> writer(builder.newStreamWriter());
  writer->write(profile, output);
  return base::OkStatus();
}

}  // namespace

bool TraceToFirefoxProfile(std::istream* input, std::ostream* output) {
  auto tp = LoadTrace(input);
  if (!tp) {
    return false;
  }

  if (base::Status status = ExportFirefoxProfile(tp.get(), output);
      !status.ok()) {
    PERFETTO_ELOG("%s", status.c_message());
    return false;
  }

  return true;
}

}  // namespace trace_to_text
}  // namespace perfetto
