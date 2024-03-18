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

#include "src/trace_processor/perfetto_sql/intrinsics/functions/firefox_profile.h"

#include <stdlib.h>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

#include "buildtools/jsoncpp/include/json/forwards.h"
#include "buildtools/jsoncpp/include/json/value.h"
#include "buildtools/jsoncpp/include/json/writer.h"
#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/trace_processor/basic_types.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/metadata_tables_py.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/profile_builder.h"

namespace perfetto {
namespace trace_processor {
namespace {

using IndexIntoCategoryList = Json::ArrayIndex;

// Schema for a Firefox Profile can be found here
// https://github.com/firefox-devtools/profiler/blob/main/src/types/profile.js
class JsonUtils {
 public:
  static constexpr IndexIntoCategoryList kDefaultCategory = 0;
  static constexpr IndexIntoCategoryList kDefaultSubcategory = 0;

  explicit JsonUtils(TraceProcessorContext* context) : context_(context) {}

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

  Json::Value CreateThread(UniqueTid utid) {
    auto thread_row = context_->storage->thread_table().FindById(
        tables::ThreadTable::Id(utid));
    PERFETTO_CHECK(thread_row.has_value());
    auto process_row = GetProcess(*thread_row);

    Json::Value thread(Json::objectValue);

    thread["processType"] = "default";
    // processStartupTime: Milliseconds,
    // processShutdownTime: Milliseconds | null,
    // registerTime: Milliseconds,
    // unregisterTime: Milliseconds | null,
    // pausedRanges: PausedRange[],
    // showMarkersInTimeline?: boolean,
    thread["name"] = GetString(thread_row->name());
    thread["isMainThread"] = false;
    //'eTLD+1'?: string,
    thread["processName"] = process_row ? GetString(process_row->name()) : "";
    thread["isJsTracer"] = false;
    thread["pid"] = process_row ? std::to_string(process_row->pid()) : "";
    thread["tid"] = thread_row->tid();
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

  std::optional<tables::ProcessTable::ConstRowReference> GetProcess(
      tables::ThreadTable::ConstRowReference thread) const {
    if (!thread.upid().has_value()) {
      return std::nullopt;
    }
    return context_->storage->process_table().FindById(
        tables::ProcessTable::Id(*thread.upid()));
  }

  const char* GetString(std::optional<StringId> id) const {
    if (!id.has_value()) {
      return "";
    }
    return context_->storage->GetString(*id).c_str();
  }
  TraceProcessorContext* const context_;
};

using IndexIntoFrameTable = size_t;
using IndexIntoStackTable = size_t;
using IndexIntoFuncTable = size_t;
using IndexIntoStringTable = size_t;

class StringTable {
 public:
  StringTable(TraceProcessorContext* context, Json::Value* string_array)
      : context_(context), string_array_(*string_array) {}

  IndexIntoStringTable InternString(StringId str) {
    if (auto it = interned_strings_.Find(str); it) {
      return *it;
    }

    auto index = string_array_.size();
    string_array_.append(context_->storage->GetString(str).ToStdString());

    interned_strings_.Insert(str, index);
    return index;
  }

 private:
  TraceProcessorContext* const context_;
  Json::Value& string_array_;
  base::FlatHashMap<StringId, IndexIntoStringTable> interned_strings_;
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

  IndexIntoFuncTable InternFunc(
      tables::StackProfileFrameTable::ConstRowReference frame) {
    if (auto it = interned_functions_.Find(frame.name()); it) {
      return *it;
    }

    auto index = AddFunc(string_table_.InternString(frame.name()));
    interned_functions_.Insert(frame.name(), index);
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
  base::FlatHashMap<StringId, IndexIntoFuncTable> interned_functions_;
};

class FrameTable {
 public:
  explicit FrameTable(TraceProcessorContext* context,
                      FuncTable* func_table,
                      Json::Value* dest)
      : context_(context), func_table_(*func_table) {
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

  IndexIntoFrameTable InternFrame(tables::StackProfileFrameTable::Id frame_id) {
    if (auto it = interned_frames_.Find(frame_id); it) {
      return *it;
    }

    auto frame =
        *context_->storage->stack_profile_frame_table().FindById(frame_id);

    auto index = AddFrame(static_cast<uint64_t>(frame.rel_pc()),
                          func_table_.InternFunc(frame));
    interned_frames_.Insert(frame_id, index);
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

  TraceProcessorContext* const context_;
  FuncTable& func_table_;
  base::FlatHashMap<FrameId, IndexIntoFrameTable> interned_frames_;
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
  explicit StackTable(TraceProcessorContext* context,
                      FrameTable* frame_table,
                      Json::Value* dest)
      : context_(context), frame_table_(*frame_table) {
    auto& stack = *dest;
    stack = Json::Value(Json::objectValue);
    frame_ = &stack["frame"];
    category_ = &stack["category"];
    subcategory_ = &stack["subcategory"];
    prefix_ = &stack["prefix"];
    length_ = &stack["length"];
  }

  Json::Value InternStack(std::optional<CallsiteId> callsite_id) {
    auto& table = context_->storage->stack_profile_callsite_table();
    if (!callsite_id.has_value()) {
      return Json::Value();
    }

    if (auto it = interned_stacks_.Find(*callsite_id); it) {
      return *it;
    }

    // TODO(carlscab): Add support for inlined functions.
    auto callsite = *table.FindById(*callsite_id);

    auto index = AddStack(frame_table_.InternFrame(callsite.frame_id()),
                          InternStack(callsite.parent_id()));
    interned_stacks_.Insert(*callsite_id, index);
    return index;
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
  TraceProcessorContext* const context_;
  FrameTable& frame_table_;
  Json::Value* frame_;
  Json::Value* category_;
  Json::Value* subcategory_;
  Json::Value* prefix_;
  Json::Value* length_;
  base::FlatHashMap<CallsiteId, IndexIntoStackTable> interned_stacks_;
};

class SamplesTable {
 public:
  SamplesTable(StackTable* stack_table, Json::Value* samples_table)
      : stack_table_(*stack_table),
        stack_((*samples_table)["stack"]),
        time_((*samples_table)["time"]),
        length_((*samples_table)["length"]) {}

  void AddSample(tables::PerfSampleTable::ConstRowReference sample) {
    stack_.append(stack_table_.InternStack(sample.callsite_id()));
    time_.append(static_cast<double>(static_cast<uint64_t>(sample.ts())) / 1e6);
    length_ = stack_.size();
  }

 private:
  StackTable& stack_table_;
  Json::Value& stack_;
  Json::Value& time_;
  Json::Value& length_;
};

class Thread {
 public:
  Thread(TraceProcessorContext* context, Json::Value* thread)
      : string_table_(context, &(*thread)["stringArray"]),
        func_table_(&string_table_, &(*thread)["funcTable"]),
        frame_table_(context, &func_table_, &(*thread)["frameTable"]),
        stack_table_(context, &frame_table_, &(*thread)["stackTable"]),
        samples_table_(&stack_table_, &(*thread)["samples"]) {}

  void AddSample(tables::PerfSampleTable::ConstRowReference sample) {
    samples_table_.AddSample(sample);
  }

 private:
  StringTable string_table_;
  FuncTable func_table_;
  FrameTable frame_table_;
  StackTable stack_table_;
  SamplesTable samples_table_;
};

class FirefoxProfile {
 public:
  explicit FirefoxProfile(TraceProcessorContext* context)
      : context_(context), profile_(JsonUtils(context).CreateProfile()) {}

  void AddSample(tables::PerfSampleTable::ConstRowReference sample) {
    GetOrCreateThread(sample.utid()).AddSample(sample);
  }

  std::pair<void*, size_t> Serialize() {
    Json::StreamWriterBuilder builder;
    std::unique_ptr<Json::StreamWriter> writer(builder.newStreamWriter());
    std::stringstream s;
    writer->write(profile_, &s);
    std::string data = s.str();
    void* dest = malloc(data.size());
    memcpy(dest, data.data(), data.size());
    return {dest, data.size()};
  }

 private:
  Thread& GetOrCreateThread(UniqueTid utid) {
    if (auto it = threads_.Find(utid); it) {
      return **it;
    }
    return **threads_
                 .Insert(utid, std::make_unique<Thread>(
                                   context_,
                                   &profile_["threads"].append(
                                       JsonUtils(context_).CreateThread(utid))))
                 .first;
  }

  TraceProcessorContext* const context_;
  Json::Value profile_;
  base::FlatHashMap<UniqueTid, std::unique_ptr<Thread>> threads_;
};

constexpr char kFunctionName[] = "FIREFOX_PROFILE";

class AggregateContext {
 public:
  explicit AggregateContext(TraceProcessorContext* tp_context)
      : tp_context_(tp_context), profile_(tp_context) {}
  base::Status Step(size_t argc, sqlite3_value** argv) {
    auto sample = ExtractSample(argc, argv);
    if (!sample.ok()) {
      return sample.status();
    }

    profile_.AddSample(*sample);
    return base::OkStatus();
  }

  void Final(sqlite3_context* ctx) {
    auto [data, size] = profile_.Serialize();
    sqlite3_result_blob(ctx, data, static_cast<int>(size), free);
  }

 private:
  base::StatusOr<tables::PerfSampleTable::ConstRowReference> ExtractSample(
      size_t argc,
      sqlite3_value** argv) {
    if (argc > 1) {
      return base::ErrStatus(
          "Invalid number of arguments. Expected 1 found %zu", argc);
    }

    auto arg = sqlite_utils::ExtractArgument(argc, argv, "sample_id", 0,
                                             SqlValue::kLong);
    if (!arg.ok()) {
      return arg.status();
    }

    if (arg->AsLong() <= std::numeric_limits<uint32_t>::max()) {
      tables::PerfSampleTable::Id id(static_cast<uint32_t>(arg->AsLong()));
      if (auto sample = tp_context_->storage->perf_sample_table().FindById(id);
          sample.has_value()) {
        return *sample;
      }
    }

    return base::ErrStatus("Invalid perf_sample id value %zu", arg->AsLong());
  }

  TraceProcessorContext* const tp_context_;
  FirefoxProfile profile_;
};

static base::Status Step(sqlite3_context* ctx,
                         size_t argc,
                         sqlite3_value** argv) {
  AggregateContext** agg_context_ptr = static_cast<AggregateContext**>(
      sqlite3_aggregate_context(ctx, sizeof(AggregateContext*)));
  if (!agg_context_ptr) {
    return base::ErrStatus("Failed to allocate aggregate context");
  }

  if (!*agg_context_ptr) {
    TraceProcessorContext* tp_context =
        static_cast<TraceProcessorContext*>(sqlite3_user_data(ctx));
    *agg_context_ptr = new AggregateContext(tp_context);
  }

  return (*agg_context_ptr)->Step(argc, argv);
}

static void StepWrapper(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
  PERFETTO_CHECK(argc >= 0);

  base::Status status = Step(ctx, static_cast<size_t>(argc), argv);

  if (!status.ok()) {
    sqlite_utils::SetSqliteError(ctx, kFunctionName, status);
  }
}

static void FinalWrapper(sqlite3_context* ctx) {
  AggregateContext** agg_context_ptr =
      static_cast<AggregateContext**>(sqlite3_aggregate_context(ctx, 0));

  if (!agg_context_ptr) {
    return;
  }

  (*agg_context_ptr)->Final(ctx);

  delete (*agg_context_ptr);
}

}  // namespace

base::Status FirefoxProfileFunctions::Register(sqlite3* db,
                                               TraceProcessorContext* context) {
  int flags = SQLITE_UTF8 | SQLITE_DETERMINISTIC;
  int ret =
      sqlite3_create_function_v2(db, kFunctionName, -1, flags, context, nullptr,
                                 StepWrapper, FinalWrapper, nullptr);
  if (ret != SQLITE_OK) {
    return base::ErrStatus("Unable to register function with name %s",
                           kFunctionName);
  }
  return base::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
