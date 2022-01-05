/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include "tools/trace_to_text/trace_to_text_trivial.h"

#include <memory>
#include <string>

#include <google/protobuf/descriptor.h>
#include <google/protobuf/descriptor.pb.h>
#include <google/protobuf/dynamic_message.h>
#include <google/protobuf/io/zero_copy_stream_impl.h>

#include "protos/perfetto/trace/trace.pbzero.h"
#include "tools/trace_to_text/trace.descriptor.h"

namespace perfetto {
namespace trace_to_text {

using google::protobuf::Descriptor;
using google::protobuf::DescriptorPool;
using google::protobuf::DynamicMessageFactory;
using google::protobuf::FileDescriptorSet;
using google::protobuf::Message;

std::string TraceToTextTrivial(const std::string& binary_trace_content) {
  DescriptorPool pool;
  FileDescriptorSet desc_set;
  desc_set.ParseFromArray(kTraceDescriptor.data(), kTraceDescriptor.size());
  for (const auto& desc : desc_set.file()) {
    pool.BuildFile(desc);
  }
  DynamicMessageFactory factory(&pool);
  const Descriptor* trace_descriptor =
      pool.FindMessageTypeByName("perfetto.protos.Trace");
  const Message* prototype = factory.GetPrototype(trace_descriptor);
  std::unique_ptr<Message> msg(prototype->New());
  msg->ParseFromString(binary_trace_content);
  return msg->DebugString();
}

}  // namespace trace_to_text
}  // namespace perfetto
