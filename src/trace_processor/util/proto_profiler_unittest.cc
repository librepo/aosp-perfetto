/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include <google/protobuf/compiler/importer.h>

#include "test/gtest_and_gmock.h"

#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace/trace.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "protos/perfetto/trace/track_event/chrome_mojo_event_info.pbzero.h"
#include "protos/perfetto/trace/track_event/track_event.pbzero.h"
#include "src/trace_processor/importers/track_event.descriptor.h"
#include "src/trace_processor/util/proto_profiler.h"

namespace perfetto {
namespace trace_processor {
namespace util {
namespace {

using ::google::protobuf::Descriptor;
using ::google::protobuf::FileDescriptor;
using ::google::protobuf::compiler::DiskSourceTree;
using ::google::protobuf::compiler::Importer;
using ::testing::UnorderedElementsAreArray;

class MultiFileErrorCollectorImpl
    : public google::protobuf::compiler::MultiFileErrorCollector {
 public:
  ~MultiFileErrorCollectorImpl() override;
  void AddError(const std::string&, int, int, const std::string&) override;
  void AddWarning(const std::string&, int, int, const std::string&) override;
};

MultiFileErrorCollectorImpl::~MultiFileErrorCollectorImpl() = default;

void MultiFileErrorCollectorImpl::AddError(const std::string& filename,
                                           int line,
                                           int column,
                                           const std::string& message) {
  PERFETTO_ELOG("Error %s %d:%d: %s", filename.c_str(), line, column,
                message.c_str());
}

void MultiFileErrorCollectorImpl::AddWarning(const std::string& filename,
                                             int line,
                                             int column,
                                             const std::string& message) {
  PERFETTO_ELOG("Warning %s %d:%d: %s", filename.c_str(), line, column,
                message.c_str());
}

TEST(ProtoProfiler, BasicTrace) {
  protozero::HeapBuffered<protos::pbzero::Trace> trace;
  auto* track_event = trace->add_packet()->set_track_event();
  track_event->set_chrome_mojo_event_info()->set_ipc_hash(42);
  const std::vector<uint8_t> trace_bytes = trace.SerializeAsArray();

  const Descriptor* descriptor;
  DiskSourceTree dst;
  dst.MapPath("", "");
  MultiFileErrorCollectorImpl mfe;
  Importer importer(&dst, &mfe);
  const FileDescriptor* parsed_file =
      importer.Import("protos/perfetto/trace/trace.proto");
  descriptor = parsed_file->message_type(0);
  ASSERT_TRUE(descriptor);

  SizeProfileComputer computer;
  const auto got_map =
      computer.Compute(trace_bytes.data(), trace_bytes.size(), descriptor);

  // base::FlatHashMap doesn't support STL-container style iteration, so test
  // matchers don't work for it, and we need a vector (std::map would work,
  // too).
  using Item = std::pair<SizeProfileComputer::FieldPath,
                         SizeProfileComputer::SizeSamples>;
  std::vector<Item> got;
  for (auto it = got_map.GetIterator(); it; ++it) {
    got.emplace_back(it.key(), it.value());
  }
  std::vector<Item> expected{
      {{"Trace"}, {5}},
      {{"Trace", "#packet", "TracePacket"}, {5}},
      {{"Trace", "#packet", "TracePacket", "#track_event", "TrackEvent"}, {6}},
      {{"Trace", "#packet", "TracePacket", "#track_event", "TrackEvent",
        "#chrome_mojo_event_info", "ChromeMojoEventInfo"},
       {1}},
      {{"Trace", "#packet", "TracePacket", "#track_event", "TrackEvent",
        "#chrome_mojo_event_info", "ChromeMojoEventInfo", "#ipc_hash",
        "uint32"},
       {1}}};

  EXPECT_THAT(got, UnorderedElementsAreArray(expected));
}

}  // namespace
}  // namespace util
}  // namespace trace_processor
}  // namespace perfetto
