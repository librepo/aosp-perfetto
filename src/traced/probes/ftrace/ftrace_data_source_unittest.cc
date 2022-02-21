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

#include "src/traced/probes/ftrace/ftrace_data_source.h"

#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/common/data_source_descriptor.gen.h"
#include "protos/perfetto/common/ftrace_descriptor.gen.h"
#include "src/traced/probes/ftrace/atrace_wrapper.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace {

using ::perfetto::protos::gen::DataSourceDescriptor;
using ::perfetto::protos::gen::FtraceDescriptor;
using ::testing::AllOf;
using ::testing::DoAll;
using ::testing::ElementsAre;
using ::testing::NotNull;
using ::testing::Property;
using ::testing::Return;
using ::testing::SetArgPointee;

struct MockRunAtrace {
  MockRunAtrace() {
    static MockRunAtrace* instance;
    instance = this;
    SetRunAtraceForTesting(
        [](const std::vector<std::string>& args, std::string* output) {
          return instance->RunAtrace(args, output);
        });
  }

  ~MockRunAtrace() { SetRunAtraceForTesting(nullptr); }

  MOCK_METHOD2(RunAtrace, bool(const std::vector<std::string>&, std::string*));
};

TEST(FtraceDataSourceTest, FillDataSourceInfo) {
  DataSourceDescriptor dsd;
  MockRunAtrace atrace;

  EXPECT_CALL(atrace,
              RunAtrace(ElementsAre("atrace", "--list_categories"), NotNull()))
      .WillOnce(DoAll(SetArgPointee<1>(R"(cat1 - First category
                                          cat2 - Second category)"),
                      Return(true)));

  FtraceDataSource::FillDataSourceInfo(&dsd);

  FtraceDescriptor ftd;
  EXPECT_TRUE(ftd.ParseFromString(dsd.ftrace_descriptor_raw()));
  EXPECT_THAT(
      ftd.atrace_categories(),
      ElementsAre(
          AllOf(Property(&FtraceDescriptor::AtraceCategory::name, "cat1"),
                Property(&FtraceDescriptor::AtraceCategory::description,
                         "First category")),
          AllOf(Property(&FtraceDescriptor::AtraceCategory::name, "cat2"),
                Property(&FtraceDescriptor::AtraceCategory::description,
                         "Second category"))));
}

}  // namespace
}  // namespace perfetto
