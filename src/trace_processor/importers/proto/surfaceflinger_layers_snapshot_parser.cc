/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/proto/winscope.descriptor.h"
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
    //PERFETTO_DLOG("ArgsWriter::AddInteger, k=%s, v=%ld", key.flat_key.data(), value);
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val = Variadic::Integer(value);
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  void AddUnsignedInteger(const Key& key, uint64_t value) override {
    //PERFETTO_DLOG("ArgsWriter::AddUnsignedInteger");
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val = Variadic::UnsignedInteger(value);
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  void AddString(const Key& key, const protozero::ConstChars& value) override {
    //PERFETTO_DLOG("ArgsWriter::AddString, k=%s, v=%s", key.flat_key.data(), value.ToStdString().data());
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val = Variadic::String(storage_.InternString(value));
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  void AddString(const Key& key, const std::string& value) override {
    //PERFETTO_DLOG("ArgsWriter::AddString");
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val =
        Variadic::String(storage_.InternString(base::StringView(value)));
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  void AddDouble(const Key& key, double value) override {
    //PERFETTO_DLOG("ArgsWriter::AddDouble");
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val = Variadic::Real(value);
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  void AddPointer(const Key& key, const void* value) override {
    //PERFETTO_DLOG("ArgsWriter::AddPointer");
    const auto flat_key_id =
        storage_.InternString(base::StringView(key.flat_key));
    const auto key_id = storage_.InternString(base::StringView(key.key));
    const auto variadic_val =
        Variadic::Pointer(reinterpret_cast<uintptr_t>(value));
    inserter_.AddArg(flat_key_id, key_id, variadic_val);
  }

  void AddBoolean(const Key& key, bool value) override {
    //PERFETTO_DLOG("ArgsWriter::AddBoolean");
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
    //PERFETTO_DLOG("ArgsWriter::AddNull");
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

SurfaceFlingerLayersSnapshotParser::SurfaceFlingerLayersSnapshotParser(
    TraceProcessorContext* context)
    : context_{context},
      args_parser_{pool_}
{
  pool_.AddFromFileDescriptorSet(kWinscopeDescriptor.data(), kWinscopeDescriptor.size());
}

void SurfaceFlingerLayersSnapshotParser::Parse(int64_t timestamp, protozero::ConstBytes blob) {
  const auto snapshotDecoder = protos::pbzero::LayersSnapshotProto::Decoder{blob.data, blob.size};
  auto snapshot = tables::SurfaceFlingerLayersSnapshotTable::Row{};
  snapshot.timestamp = timestamp;
  const auto snapshotId = context_->storage->mutable_surfaceflinger_layers_snapshot_table()->Insert(snapshot).id;

  auto inserter = context_->args_tracker->AddArgsTo(snapshotId);
  auto writer = ArgsWriter{inserter, *context_->storage.get()};
  const auto status = args_parser_.ParseMessage(blob, kLayersSnapshotProtoName, &kLayersSnapshotFieldsToArgsParse, writer);
  if (!status.ok()) {
    PERFETTO_ELOG("Error while adding args for layers snapshot (row id = %d): %s", snapshotId.value, status.c_message());
  }

  const auto layersDecoder = protos::pbzero::LayersProto::Decoder{snapshotDecoder.layers().data, snapshotDecoder.layers().size};
  for (auto it = layersDecoder.layers(); it; ++it) {
    ParseLayer(it->as_bytes(), snapshotId);
  }

  context_->args_tracker->Flush();
}

void SurfaceFlingerLayersSnapshotParser::ParseLayer(protozero::ConstBytes blob, tables::SurfaceFlingerLayersSnapshotTable::Id snapshotId) {
  auto layer = tables::SurfaceFlingerLayerTable::Row{};
  layer.snapshot_id = snapshotId;
  const auto layerId = context_->storage->mutable_surfaceflinger_layer_table()->Insert(layer).id;

  auto inserter = context_->args_tracker->AddArgsTo(layerId);
  auto writer = ArgsWriter{inserter, *context_->storage.get()};
  const auto status = args_parser_.ParseMessage(blob, kLayerProtoName, nullptr /* parse all fields */, writer);
  if (!status.ok()) {
    PERFETTO_ELOG("Error while adding args for layer (row id = %d): %s", layerId.value, status.c_message());
  }
}


}  // namespace trace_processor
}  // namespace perfetto
