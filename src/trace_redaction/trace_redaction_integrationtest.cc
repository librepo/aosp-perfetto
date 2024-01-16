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

#include "find_package_uid/find_package_uid.h"
#include "protos/perfetto/trace/android/packages_list.pbzero.h"
#include "prune_package_list/prune_package_list.h"
#include "src/base/test/utils.h"
#include "test/gtest_and_gmock.h"
#include "trace_redaction.h"

namespace perfetto::trace_redaction {

namespace {
using PackagesList = protos::pbzero::PackagesList;
using PackageInfo = protos::pbzero::PackagesList::PackageInfo;
using TracePacket = protos::pbzero::TracePacket;

constexpr std::string_view kTracePath =
    "test/data/trace_redaction/jank_high_cpu.pftrace";

constexpr std::string_view kPackageName =
    "com.google.android.inputmethod.latin";
constexpr uint64_t kPackageUid = 10194;
}  // namespace

class CollectPackageInfoLists final : public TraceRedaction::Listener {
 public:
  void OnTransform(const std::string& buffer) override {
    const TracePacket::Decoder packet_decoder(buffer);

    if (!packet_decoder.has_packages_list()) {
      return;
    }

    const PackagesList::Decoder list_decoder(packet_decoder.packages_list());

    if (!list_decoder.has_packages()) {
      return;
    }

    for (auto it = list_decoder.packages(); it; ++it) {
      infos.push_back(it->as_std_string());
    }
  }

  std::vector<std::string> infos;
};

TEST(TraceRedactionTest, FindsPackageAndFiltersPackageList) {
  const auto trace_path = base::GetTestDataPath(std::string(kTracePath));

  TraceRedaction redaction;
  redaction.Collectors()->emplace_back(new FindPackageUid());
  redaction.Transformers()->emplace_back(new PrunePackageList());

  CollectPackageInfoLists listener;
  auto result = redaction.Redact(trace_path, kPackageName, &listener);

  ASSERT_TRUE(result.ok()) << result.status().message();
  ASSERT_EQ(kPackageName, result->package_name);
  ASSERT_EQ(kPackageUid, result->package_uid);

  // There should only be one PackageInfo.
  ASSERT_EQ(1u, listener.infos.size());

  const auto& buffer = listener.infos.back();
  const PackageInfo::Decoder info(buffer);

  ASSERT_TRUE(info.has_name());
  ASSERT_EQ(kPackageName, info.name().ToStdString());

  ASSERT_TRUE(info.has_uid());
  ASSERT_EQ(kPackageUid, info.uid());
}

}  // namespace perfetto::trace_redaction
