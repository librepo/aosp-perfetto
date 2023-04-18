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

#include "src/trace_processor/importers/proto/surfaceflinger_transactions_parser.h"

#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/proto/winscope.descriptor.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "protos/perfetto/trace/android/surfaceflinger_transactions.pbzero.h"

namespace perfetto {
namespace trace_processor {
namespace {

//TODO: remove code duplication (?)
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

SurfaceFlingerTransactionsParser::SurfaceFlingerTransactionsParser(
    TraceProcessorContext* context)
    : context_{context},
      args_parser_{pool_}
{
  pool_.AddFromFileDescriptorSet(kWinscopeDescriptor.data(), kWinscopeDescriptor.size());
}

void SurfaceFlingerTransactionsParser::Parse(int64_t timestamp, protozero::ConstBytes blob) {
  const auto traceEntryDecoder = protos::pbzero::TransactionTraceEntry::Decoder{blob.data, blob.size};
  auto row = tables::SurfaceFlingerTransactionsTable::Row{};
  row.timestamp = timestamp;
  const auto rowId = context_->storage->mutable_surfaceflinger_transactions_table()->Insert(row).id;

  auto inserter = context_->args_tracker->AddArgsTo(rowId);
  auto writer = ArgsWriter{inserter, *context_->storage.get()};
  auto status = args_parser_.ParseMessage(blob, kTransactionTraceEntryProtoName, nullptr /* parse all fields */, writer);
  if (!status.ok()) {
    PERFETTO_ELOG("Error while adding args for transaction trace entry (row id = %d): %s", rowId.value, status.c_message());
  }

  context_->args_tracker->Flush();
}

}  // namespace trace_processor
}  // namespace perfetto
