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

#include "src/trace_redaction/trace_redaction_test_util.h"

#include "protos/perfetto/trace/android/packages_list.gen.h"

namespace perfetto::trace_redaction {

std::unique_ptr<PackageInfo> TraceRedactionTestUtil::CreateFakePackage(
    const std::string& name,
    uint64_t uid) {
  protos::gen::PackagesList::PackageInfo info;
  info.set_name(name);
  info.set_uid(uid);
  info.set_debuggable(true);
  info.set_profileable_from_shell(false);
  info.set_version_code(34);

  auto bytes = info.SerializeAsArray();

  return std::make_unique<PackageInfo>(bytes.data(), bytes.size());
}

}  // namespace perfetto::trace_redaction
