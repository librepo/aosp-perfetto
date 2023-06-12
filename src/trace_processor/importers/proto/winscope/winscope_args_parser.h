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

#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/proto_to_args_parser.h"

namespace perfetto {
namespace trace_processor {

class WinscopeArgsParser : public util::ProtoToArgsParser::Delegate {
 public:
  using Key = util::ProtoToArgsParser::Key;

  WinscopeArgsParser(ArgsTracker::BoundInserter& inserter,
                     TraceStorage& storage);
  ~WinscopeArgsParser() override;
  void AddInteger(const Key& key, int64_t value) override;
  void AddUnsignedInteger(const Key& key, uint64_t value) override;
  void AddString(const Key& key, const protozero::ConstChars& value) override;
  void AddString(const Key& key, const std::string& value) override;
  void AddDouble(const Key& key, double value) override;
  void AddPointer(const Key& key, const void* value) override;
  void AddBoolean(const Key& key, bool value) override;
  bool AddJson(const Key&, const protozero::ConstChars&) override;
  void AddNull(const Key& key) override;
  size_t GetArrayEntryIndex(const std::string& array_key) override;
  size_t IncrementArrayEntryIndex(const std::string& array_key) override;
  PacketSequenceStateGeneration* seq_state() override;

 protected:
  InternedMessageView* GetInternedMessageView(uint32_t field_id,
                                              uint64_t iid) override;

 private:
  ArgsTracker::BoundInserter& inserter_;
  TraceStorage& storage_;
};

}  // namespace trace_processor
}  // namespace perfetto
