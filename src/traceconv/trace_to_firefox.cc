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
#include <string>
#include <utility>
#include <vector>

#include "buildtools/jsoncpp/include/json/forwards.h"
#include "buildtools/jsoncpp/include/json/value.h"
#include "buildtools/jsoncpp/include/json/writer.h"
#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/hash.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/trace_processor.h"
#include "src/trace_processor/util/status_macros.h"
#include "src/traceconv/utils.h"

namespace perfetto {
namespace trace_to_text {
namespace {

using IndexIntoCategoryList = size_t;
using IndexIntoFrameTable = size_t;
using IndexIntoStackTable = size_t;
using IndexIntoFuncTable = size_t;
using IndexIntoStringTable = size_t;

// CategoryList type in
// https://github.com/firefox-devtools/profiler/blob/main/src/types/profile.js
class CategoryList {
 public:
  static constexpr IndexIntoCategoryList kDefaultCategory = 0;
  static constexpr IndexIntoCategoryList kDefaultSubcategory = 0;

  explicit CategoryList(Json::Value* meta)
      : categories_((*meta)["categories"]) {
    categories_ = Json::Value(Json::arrayValue);
    Add("Other", "grey", {"Other"});
  }

  IndexIntoCategoryList Add(std::string name,
                            std::string color,
                            std::vector<std::string> subcategories) {
    IndexIntoCategoryList index = categories_.size();
    auto& cat = categories_.append(Json::objectValue);
    cat["name"] = std::move(name);
    cat["color"] = std::move(color);
    auto& subcats = cat["subcategories"];
    for (auto& subcat : subcategories) {
      subcats.append(std::move(subcat));
    }
    return index;
  }

 private:
  Json::Value& categories_;
};

// UniqueStringArray type in
// https://github.com/firefox-devtools/profiler/blob/main/src/types/profile.js
class UniqueStringArray {
 public:
  explicit UniqueStringArray(Json::Value* thread)
      : string_array_((*thread)["stringArray"]) {
    string_array_ = Json::arrayValue;
  }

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

// FuncTable type in
// https://github.com/firefox-devtools/profiler/blob/main/src/types/profile.js
class FuncTable {
 public:
  explicit FuncTable(Json::Value* thread)
      : string_table_(thread),
        func_table_((*thread)["funcTable"]),
        name_(func_table_["name"]),
        is_js_(func_table_["isJS"]),
        relevant_for_js_(func_table_["relevantForJS"]),
        resource_(func_table_["resource"]),
        file_name_(func_table_["fileName"]),
        line_number_(func_table_["lineNumber"]),
        column_number_(func_table_["columnNumber"]),
        length_(func_table_["length"]) {
    // Array<IndexIntoStringTable>
    name_ = Json::Value(Json::arrayValue);
    // Array<boolean>
    is_js_ = Json::Value(Json::arrayValue);
    // Array<boolean>
    relevant_for_js_ = Json::Value(Json::arrayValue);
    // Array<IndexIntoResourceTable | -1>
    resource_ = Json::Value(Json::arrayValue);
    // Array<IndexIntoStringTable | null>
    file_name_ = Json::Value(Json::arrayValue);
    // Array<number | null>
    line_number_ = Json::Value(Json::arrayValue);
    // Array<number | null>
    column_number_ = Json::Value(Json::arrayValue);
    // number
    length_ = 0;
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
    name_.append(name);
    is_js_.append(false);
    relevant_for_js_.append(false);
    resource_.append(-1);
    file_name_.append(Json::Value());
    line_number_.append(Json::Value());
    column_number_.append(Json::Value());
    length_ = name_.size();
    return name_.size() - 1;
  }

  UniqueStringArray string_table_;
  Json::Value& func_table_;
  Json::Value& name_;
  Json::Value& is_js_;
  Json::Value& relevant_for_js_;
  Json::Value& resource_;
  Json::Value& file_name_;
  Json::Value& line_number_;
  Json::Value& column_number_;
  Json::Value& length_;
  base::FlatHashMap<std::string, IndexIntoFuncTable> interned_functions_;
};

// FrameTable type in
// https://github.com/firefox-devtools/profiler/blob/main/src/types/profile.js
class FrameTable {
 public:
  explicit FrameTable(Json::Value* thread)
      : func_table_(thread),
        frame_table_((*thread)["frameTable"]),
        address_(frame_table_["address"]),
        inline_depth_(frame_table_["inlineDepth"]),
        category_(frame_table_["category"]),
        subcategory_(frame_table_["subcategory"]),
        func_(frame_table_["func"]),
        native_symbol_(frame_table_["nativeSymbol"]),
        inner_window_id_(frame_table_["innerWindowID"]),
        implementation_(frame_table_["implementation"]),
        line_(frame_table_["line"]),
        column_(frame_table_["column"]),
        length_(frame_table_["length"]) {
    // Array<Address | -1>
    address_ = Json::Value(Json::arrayValue);
    // number[]
    inline_depth_ = Json::Value(Json::arrayValue);
    // (IndexIntoCategoryList | null)[]
    category_ = Json::Value(Json::arrayValue);
    // (IndexIntoSubcategoryListForCategory | null)[]
    subcategory_ = Json::Value(Json::arrayValue);
    // IndexIntoFuncTable[]
    func_ = Json::Value(Json::arrayValue);
    // (IndexIntoNativeSymbolTable | null)[]
    native_symbol_ = Json::Value(Json::arrayValue);
    // (InnerWindowID | null)[]
    inner_window_id_ = Json::Value(Json::arrayValue);
    //  (IndexIntoStringTable | null)[]
    implementation_ = Json::Value(Json::arrayValue);
    // (number | null)[]
    line_ = Json::Value(Json::arrayValue);
    // (number | null)[]
    column_ = Json::Value(Json::arrayValue);
    // number
    length_ = 0;
  }

  IndexIntoFrameTable InternFrame(int64_t frame_id,
                                  int64_t inline_depth,
                                  uint64_t address,
                                  const std::string& name) {
    InterningKey key{frame_id, inline_depth};
    if (auto it = interned_frames_.Find(key); it) {
      return *it;
    }

    auto index = AddFrame(address, func_table_.InternFunc(name));
    interned_frames_.Insert(key, index);
    return index;
  }

 private:
  struct InterningKey {
    int64_t frame_id;
    int64_t inline_depth;

    bool operator==(const InterningKey& o) const {
      return frame_id == o.frame_id && inline_depth == o.inline_depth;
    }

    struct Hasher {
      size_t operator()(const InterningKey& o) const {
        return static_cast<size_t>(
            base::Hasher::Combine(o.frame_id, o.inline_depth));
      }
    };
  };

  IndexIntoFrameTable AddFrame(uint64_t address, IndexIntoFuncTable func) {
    address_.append(address);
    inline_depth_.append(0);
    category_.append(CategoryList::kDefaultCategory);
    subcategory_.append(CategoryList::kDefaultSubcategory);
    func_.append(func);
    native_symbol_.append(Json::Value());
    inner_window_id_.append(Json::Value());
    implementation_.append(Json::Value());
    line_.append(Json::Value());
    column_.append(Json::Value());
    length_ = address_.size();
    return address_.size() - 1;
  }

  FuncTable func_table_;
  Json::Value& frame_table_;
  Json::Value& address_;
  Json::Value& inline_depth_;
  Json::Value& category_;
  Json::Value& subcategory_;
  Json::Value& func_;
  Json::Value& native_symbol_;
  Json::Value& inner_window_id_;
  Json::Value& implementation_;
  Json::Value& line_;
  Json::Value& column_;
  Json::Value& length_;

  base::FlatHashMap<InterningKey, IndexIntoFrameTable, InterningKey::Hasher>
      interned_frames_;
};

// StackTable type in
// https://github.com/firefox-devtools/profiler/blob/main/src/types/profile.js
class StackTable {
 public:
  explicit StackTable(trace_processor::TraceProcessor* tp, Json::Value* thread)
      : tp_(*tp),
        frame_table_(thread),
        stack_table_((*thread)["stackTable"]),
        frame_(stack_table_["frame"]),
        category_(stack_table_["category"]),
        subcategory_(stack_table_["subcategory"]),
        prefix_(stack_table_["prefix"]),
        length_(stack_table_["length"]) {
    // IndexIntoFrameTable[]
    frame_ = Json::Value(Json::arrayValue);
    // IndexIntoCategoryList[]
    category_ = Json::Value(Json::arrayValue);
    // IndexIntoSubcategoryListForCategory[]
    subcategory_ = Json::Value(Json::arrayValue);
    // Array<IndexIntoStackTable | null>
    prefix_ = Json::Value(Json::arrayValue);
    // number
    length_ = 0;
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
    frame_.append(frame);
    category_.append(CategoryList::kDefaultCategory);
    subcategory_.append(CategoryList::kDefaultSubcategory);
    prefix_.append(parent_stack);
    length_ = frame_.size();
    return frame_.size() - 1;
  }

 private:
  trace_processor::TraceProcessor& tp_;
  FrameTable frame_table_;
  Json::Value& stack_table_;
  Json::Value& frame_;
  Json::Value& category_;
  Json::Value& subcategory_;
  Json::Value& prefix_;
  Json::Value& length_;
  base::FlatHashMap<int64_t, IndexIntoStackTable> interned_stacks_;
};

// SamplesTable type in
// https://github.com/firefox-devtools/profiler/blob/main/src/types/profile.js
class SamplesTable {
 public:
  SamplesTable(trace_processor::TraceProcessor* tp, Json::Value* thread)
      : tp_(*tp),
        stack_table_(tp, thread),
        samples_((*thread)["samples"]),
        stack_(samples_["stack"]),
        time_(samples_["time"]),
        length_(samples_["length"]) {
    // Array<IndexIntoStackTable | null>
    stack_ = Json::Value(Json::arrayValue);
    // Milliseconds[]
    time_ = Json::Value(Json::arrayValue);
    // null | number[]
    samples_["weight"] = Json::nullValue;
    // 'samples' | 'tracing-ms' | 'bytes'
    samples_["weightType"] = "samples";

    // threadCPUDelta?: Array<number | null>,
    // threadId?: Tid[],

    // number
    length_ = 0;
  }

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
  StackTable stack_table_;
  Json::Value& samples_;
  Json::Value& stack_;
  Json::Value& time_;
  Json::Value& length_;
};

// Thread type in
// https://github.com/firefox-devtools/profiler/blob/main/src/types/profile.js
class Thread {
 public:
  static base::StatusOr<Json::Value> Create(trace_processor::TraceProcessor& tp,
                                            int64_t utid) {
    Thread thread(&tp);
    RETURN_IF_ERROR(thread.Init(utid));
    RETURN_IF_ERROR(thread.samples_table_.AddSamplesForThread(utid));
    return std::move(thread.thread_);
  }

 private:
  explicit Thread(trace_processor::TraceProcessor* tp)
      : tp_(*tp), thread_(Json::objectValue), samples_table_(tp, &thread_) {}

  base::Status Init(int64_t utid) {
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

    thread_["processType"] = "default";
    // processStartupTime: Milliseconds,
    // processShutdownTime: Milliseconds | null,
    // registerTime: Milliseconds,
    // unregisterTime: Milliseconds | null,
    // pausedRanges: PausedRange[],
    // showMarkersInTimeline?: boolean,
    thread_["name"] = thread_name;
    thread_["isMainThread"] = false;
    //'eTLD+1'?: string,
    thread_["processName"] = process_name;
    thread_["isJsTracer"] = false;
    thread_["pid"] = pid;
    thread_["tid"] = tid;
    // samples
    // jsAllocations?: JsAllocationsTable,
    // nativeAllocations?: NativeAllocationsTable,
    thread_["markers"] = CreateRawMarkerTable();
    // stackTable
    // frameTable

    thread_["stringArray"] = Json::Value(Json::arrayValue);
    // funcTable
    thread_["resourceTable"] = CreateResourceTable();
    thread_["nativeSymbols"] = CreateNativeSymbolTable();
    // jsTracer?: JsTracerTable,
    //  isPrivateBrowsing?: boolean,
    // userContextId?: number,

    return base::OkStatus();
  }

 private:
  static Json::Value CreateResourceTable() {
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

  static Json::Value CreateNativeSymbolTable() {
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

  static Json::Value CreateRawMarkerTable() {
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

  trace_processor::TraceProcessor& tp_;
  Json::Value thread_;
  SamplesTable samples_table_;
};

// ProfileMeta type in
// https://github.com/firefox-devtools/profiler/blob/main/src/types/profile.js
class ProfileMeta {
 public:
  explicit ProfileMeta(Json::Value* profile)
      : meta_((*profile)["meta"]), categories_(&meta_) {
    meta_["interval"] = 1;
    meta_["startTime"] = 0;
    // endTime?: Milliseconds,
    // profilingStartTime?: Milliseconds,
    // profilingEndTime?: Milliseconds,
    meta_["processType:"] = 0;  // Default
    // extensions?: ExtensionTable,
    meta_["product"] = "TODO";
    meta_["stackwalk"] = 1;
    // debug?: boolean,
    meta_["version"] = 29;                     // Taken from a generated profile
    meta_["preprocessedProfileVersion"] = 48;  // Taken from a generated profile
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
    meta_["markerSchema"] = Json::Value(Json::arrayValue);
    auto& sample_units = meta_["sampleUnits"];
    sample_units["time"] = "ms";
    sample_units["eventDelay"] = "ms";
    sample_units["threadCPUDelta"] = "µs";
    // device?: string,
    meta_["importedFrom"] = "perfetto";
    // usesOnlyOneStackType?: boolean,
    // doesNotUseFrameImplementation?: boolean,
    // sourceCodeIsNotOnSearchfox?: boolean,
    // extra?: ExtraProfileInfoSection[],
    // initialVisibleThreads?: ThreadIndex[],
    // initialSelectedThreads?: ThreadIndex[],
    // keepProfileThreadOrder?: boolean,
    // gramsOfCO2ePerKWh?: number,
  }

 private:
  Json::Value& meta_;
  CategoryList categories_;
};

// Schema for a Firefox Profile can be found here
// https://github.com/firefox-devtools/profiler/blob/main/src/types/profile.js
class FirefoxProfile {
 public:
  explicit FirefoxProfile(trace_processor::TraceProcessor* tp)
      : tp_(*tp),
        profile_(Json::objectValue),
        metadata_(&profile_),
        threads_(profile_["threads"]) {
    profile_["libs"] = Json::Value(Json::arrayValue);
    // pages?: PageList,
    // counters?: Counter[],
    // profilerOverhead?: ProfilerOverhead[],
    threads_ = Json::Value(Json::arrayValue);
    // profilingLog?: ProfilingLog,
    // profileGatheringLog?: ProfilingLog,
  }

  base::Status AddThreads() {
    auto it = tp_.ExecuteQuery("SELECT DISTINCT UTID FROM PERF_SAMPLE;");
    while (it.Next()) {
      RETURN_IF_ERROR(AddThread(it.Get(0).AsLong()));
    }
    return it.Status();
  }

  const Json::Value& value() const { return profile_; }

 private:
  base::Status AddThread(int64_t utid) {
    ASSIGN_OR_RETURN(Json::Value t, Thread::Create(tp_, utid));
    threads_.append(std::move(t));
    return base::OkStatus();
  }

  trace_processor::TraceProcessor& tp_;
  Json::Value profile_;
  ProfileMeta metadata_;
  Json::Value& threads_;
};

base::Status ExportFirefoxProfile(trace_processor::TraceProcessor* tp,
                                  std::ostream* output) {
  FirefoxProfile profile(tp);
  RETURN_IF_ERROR(profile.AddThreads());
  Json::StreamWriterBuilder builder;
  std::unique_ptr<Json::StreamWriter> writer(builder.newStreamWriter());
  writer->write(profile.value(), output);
  return base::OkStatus();
}

std::unique_ptr<trace_processor::TraceProcessor> LoadTrace(
    std::istream* input) {
  trace_processor::Config config;
  std::unique_ptr<trace_processor::TraceProcessor> tp =
      trace_processor::TraceProcessor::CreateInstance(config);

  if (!ReadTraceUnfinalized(tp.get(), input)) {
    return nullptr;
  }
  tp->NotifyEndOfFile();
  return tp;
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
