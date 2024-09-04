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

#ifndef SRC_PROTOVM_TEST_SAMPLE_PACKETS_H_
#define SRC_PROTOVM_TEST_SAMPLE_PACKETS_H_

#include <string>

#include "perfetto/protozero/field.h"

#include "src/protovm/test/protos/incremental_trace.pb.h"

namespace perfetto {
namespace protovm {
namespace test {

class SamplePackets {
 public:
  protozero::ConstBytes TraceEntryWithTwoElements() {
    protos::TraceEntry entry;
    {
      auto* element = entry.add_elements();
      element->set_id(0);
      element->set_value(10);
    }
    {
      auto* element = entry.add_elements();
      element->set_id(1);
      element->set_value(11);
    }

    return SerializeAsConstBytes(entry);
  }

  protozero::ConstBytes PatchWithInitialState() {
    protos::Patch patch;

    auto* element10 = patch.add_elements_to_set();
    element10->set_id(10);
    element10->set_value(100);

    auto* element11 = patch.add_elements_to_set();
    element11->set_id(11);
    element11->set_value(110);

    return SerializeAsConstBytes(patch);
  }

  protozero::ConstBytes PatchWithDelOperation() {
    protos::Patch patch;
    patch.add_elements_to_delete(10);
    return SerializeAsConstBytes(patch);
  }

 private:
  std::string data_;

  template <typename Proto>
  protozero::ConstBytes SerializeAsConstBytes(const Proto& proto) {
    data_ = proto.SerializeAsString();
    return ::protozero::ConstBytes{
        reinterpret_cast<std::uint8_t*>(data_.data()), data_.size()};
  }
};

}  // namespace test
}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_TEST_SAMPLE_PACKETS_H_
