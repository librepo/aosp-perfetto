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

#include "find_package_uid.h"

#include <protos/third_party/statsd/shell_data.pbzero.h>

#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/trace/android/packages_list.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {
namespace {

using PackagesList_PackageInfo = protos::pbzero::PackagesList_PackageInfo;
using PackagesList = protos::pbzero::PackagesList;

/**
 * Case insensitive check for a string vs const char (built-in functions don't
 * support ConstChars). Package names should be lowercase, but this check is
 * meant to be more forgiving.
 */
bool CheckName(const std::string_view& expected,
               const protozero::ConstChars& actual) {
  if (expected.length() != actual.size) {
    return false;
  }

  for (size_t i = 0; i < actual.size; i++) {
    if (std::tolower(expected[i]) != std::tolower(actual.data[i])) {
      return false;
    }
  }

  return true;
}

}  // namespace

FindPackageUid::FindPackageUid() = default;

FindPackageUid::~FindPackageUid() = default;

base::StatusOr<Collecting> FindPackageUid::Invoke(
    const protos::pbzero::TracePacket_Decoder& packet,
    Context* context) const {
  if (context->package_name.empty()) {
    return base::ErrStatus("FindPackageUid: missing package name.");
  }

  // Skip package and move onto the next packet.
  if (!packet.has_packages_list()) {
    return Collecting::kContinue;
  }

  const PackagesList::Decoder pkg_list_decoder(packet.packages_list());

  if (!pkg_list_decoder.has_packages()) {
    return Collecting::kContinue;
  }

  for (auto pkg_it = pkg_list_decoder.packages(); pkg_it; ++pkg_it) {
    const auto pkg_info = PackagesList_PackageInfo::Decoder(pkg_it->as_bytes());

    if (pkg_info.has_name() && pkg_info.has_uid()) {
      if (CheckName(context->package_name, pkg_info.name())) {
        context->package_uid = pkg_info.uid();
        return Collecting::kStop;
      }
    }
  }

  return Collecting::kContinue;
}

}  // namespace perfetto::trace_redaction
