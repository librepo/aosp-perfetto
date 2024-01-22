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

#include "find_package_info.h"

#include "include/perfetto/base/status.h"
#include "protos/perfetto/trace/android/packages_list.pbzero.h"
#include "protos/perfetto/trace/trace.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {

namespace {

bool IsThePackage(const std::string& expected,
                  const protozero::ConstChars& actual) {
  if (expected.size() != actual.size) {
    return false;
  }

  size_t min_size = std::min(expected.size(), actual.size);

  for (size_t i = 0; i < min_size; i++) {
    char left = expected[i];
    char right = actual.data[i];

    if (std::tolower(left) != std::tolower(right)) {
      return false;
    }
  }

  return true;
}

}  // namespace

perfetto::base::Status FindPackageInfo::Invoke(
    const protos::pbzero::Trace::Decoder& trace_decoder,
    Context* context) const {
  if (context->package_name.empty()) {
    return base::ErrStatus(
        "FindPackageInfo Failed - missing input (package name input).");
  }

  if (context->package_uid.has_value()) {
    return base::ErrStatus("FindPackageInfo Failed - package uid already set.");
  }

  for (auto packet_it = trace_decoder.packet(); packet_it; ++packet_it) {
    protos::pbzero::TracePacket_Decoder packet_decoder(*packet_it);

    if (!packet_decoder.has_packages_list()) {
      continue;
    }

    protos::pbzero::PackagesList_Decoder list_decoder(
        packet_decoder.packages_list());

    if (!list_decoder.has_packages()) {
      continue;
    }

    for (auto info_it = list_decoder.packages(); info_it; ++info_it) {
      protos::pbzero::PackagesList_PackageInfo_Decoder info_decoder(*info_it);

      if (info_decoder.has_uid() && info_decoder.has_name()) {
        if (IsThePackage(context->package_name, info_decoder.name())) {
          context->package_uid = info_decoder.uid();
          return base::OkStatus();
        }
      }
    }
  }

  return base::ErrStatus(
      "FindPackageInfo Failed - could not find package uid.");
}

}  // namespace perfetto::trace_redaction

#include "find_package_info.h"
