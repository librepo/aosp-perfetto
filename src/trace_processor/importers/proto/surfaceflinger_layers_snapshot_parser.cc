/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/trace_processor/importers/proto/surfaceflinger_layers_snapshot_parser.h"

#include "perfetto/ext/base/utils.h"
#include "perfetto/protozero/field.h"
#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/importers/proto/winscope.descriptor.h"
#include "src/trace_processor/storage/trace_storage.h"

#include "src/trace_processor/types/trace_processor_context.h"
#include "protos/perfetto/trace/android/surfaceflinger_layers.pbzero.h"


namespace perfetto {
namespace trace_processor {
namespace {

class ArgsWriter : public util::ProtoToArgsParser::Delegate {
 public:
  ArgsWriter(ArgsTracker::BoundInserter& inserter, TraceStorage& storage)
      : inserter_{inserter}, storage_{storage} {}
  ~ArgsWriter() override = default;

  using Key = util::ProtoToArgsParser::Key;

  void AddInteger(const Key& key, int64_t value) override {
    PERFETTO_DLOG("ArgsWriter::AddInteger, k=%s, v=%ld", key.flat_key.data(), value);
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val = Variadic::Integer(value);
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  void AddUnsignedInteger(const Key& key, uint64_t value) override {
    PERFETTO_DLOG("ArgsWriter::AddUnsignedInteger");
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val = Variadic::UnsignedInteger(value);
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  void AddString(const Key& key, const protozero::ConstChars& value) override {
    PERFETTO_DLOG("ArgsWriter::AddString, k=%s, v=%s", key.flat_key.data(), value.ToStdString().data());
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val = Variadic::String(storage_.InternString(value));
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  void AddString(const Key& key, const std::string& value) override {
    PERFETTO_DLOG("ArgsWriter::AddString");
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val =
        Variadic::String(storage_.InternString(base::StringView(value)));
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  void AddDouble(const Key& key, double value) override {
    PERFETTO_DLOG("ArgsWriter::AddDouble");
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val = Variadic::Real(value);
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  void AddPointer(const Key& key, const void* value) override {
    PERFETTO_DLOG("ArgsWriter::AddPointer");
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val =
        Variadic::Pointer(reinterpret_cast<uintptr_t>(value));
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  void AddBoolean(const Key& key, bool value) override {
    PERFETTO_DLOG("ArgsWriter::AddBoolean");
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val = Variadic::Boolean(value);
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  bool AddJson(const Key&, const protozero::ConstChars&) override {
    PERFETTO_DLOG("ArgsWriter::AddJson");
    PERFETTO_FATAL("Unexpected JSON value when parsing statsd data");
  }

  void AddNull(const Key& key) override {
    PERFETTO_DLOG("ArgsWriter::AddNull");
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val = Variadic::Null();
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  size_t GetArrayEntryIndex(const std::string& array_key) override {
    PERFETTO_DLOG("ArgsWriter::GetArrayEntryIndex");
    base::ignore_result(array_key);
    return 0;
  }

  size_t IncrementArrayEntryIndex(const std::string& array_key) override {
    PERFETTO_DLOG("ArgsWriter::IncrementArrayEntryIndex");
    base::ignore_result(array_key);
    return 0;
  }

  PacketSequenceStateGeneration* seq_state() override { return nullptr; }

 protected:
  InternedMessageView* GetInternedMessageView(uint32_t field_id,
                                              uint64_t iid) override {
    base::ignore_result(field_id);
    base::ignore_result(iid);
    return nullptr;
  }

 private:
  ArgsTracker::BoundInserter& inserter_;
  TraceStorage& storage_;
};

}  // namespace


//using LayersProto = protos::pbzero::LayersProto;
//using LayersProtoDecoder = protos::pbzero::LayersProto_Decoder

SurfaceFlingerLayersSnapshotParser::SurfaceFlingerLayersSnapshotParser(
    TraceProcessorContext* context)
    : context_{context},
      args_parser_{pool_}
{
  pool_.AddFromFileDescriptorSet(kWinscopeDescriptor.data(), kWinscopeDescriptor.size());
}

void SurfaceFlingerLayersSnapshotParser::Parse(int64_t timestamp, protozero::ConstBytes blob) {
  protos::pbzero::LayersSnapshotProto::Decoder snapshotDecoder(blob.data, blob.size);

  tables::SurfaceFlingerLayersSnapshotTable::Row row;
  row.timestamp = timestamp;
  row.vsyncid = snapshotDecoder.vsync_id();

  const auto rowId = context_->storage->mutable_surfaceflinger_layers_snapshot_table()->Insert(row).id;

  auto inserter = context_->args_tracker->AddArgsTo(rowId);
  auto writer = ArgsWriter {inserter, *context_->storage.get()};
  auto status = args_parser_.ParseMessage(blob, kProtoName, nullptr /* parse all fields */, writer);
  if (!status.ok()) {
    PERFETTO_ELOG("Failed to parse proto: %s", status.c_message());
  }


  {
    //TODO: remove this test
    //const auto dummyKey = context_->storage->InternString("dummy_key");
    //const auto dummyValueStr = "dummy_value_" + std::to_string(rowId.value);
    //const auto dummyValue = context_->storage->InternString(base::StringView {dummyValueStr});
    //inserter.AddArg(dummyKey, Variadic::String(dummyValue));
    writer.AddInteger(util::ProtoToArgsParser::Key("dummy_key"), rowId.value);
  }

  context_->args_tracker->Flush();

  PERFETTO_DLOG("Inserted surface flinger layers snapshot row: %d", rowId.value);

  //for (auto it = layersDecoder.layers(); it; ++it) {
  //  protos::pbzero::LayerProto::Decoder layerDecoder(it->data(), it->size());
  //}
}

}  // namespace trace_processor
}  // namespace perfetto
