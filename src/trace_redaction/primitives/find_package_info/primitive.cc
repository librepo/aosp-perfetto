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

#include "primitive.h"

#include <optional>
#include <string>
#include <string_view>

#include "perfetto/protozero/field.h"
#include "protos/perfetto/trace/android/packages_list.pbzero.h"
#include "protos/perfetto/trace/trace.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {
namespace {

using PackagesList_Decoder = perfetto::protos::pbzero::PackagesList_Decoder;
using PackagesList_PackageInfo_Decoder =
    perfetto::protos::pbzero::PackagesList_PackageInfo_Decoder;
using Trace_Decoder = protos::pbzero::Trace_Decoder;
using TracePacket_Decoder = perfetto::protos::pbzero::TracePacket_Decoder;

/**
 * Compares the target package name against a package list package name. This
 * explains why the parameters differ (string_view and ConstChars).
 */
bool NameEquals(const std::string_view& left,
                const protozero::ConstChars& right) {
  if (left.size() != right.size) {
    return false;
  }

  const size_t size = right.size;

  const char* l_ptr = left.data();
  const char* r_ptr = right.data;

  for (size_t i = 0; i < size; i++) {
    if (std::tolower(*(l_ptr + i)) != std::tolower(*(r_ptr + i))) {
      return false;
    }
  }

  return true;
}

/**
 * Returns the index of the first entry in `package` with a name equal to
 * `target_name`. Search is case insensitive.
 */
std::optional<PackageInfo> FindPackage(
    const PackagesList_Decoder& packages_list_decoder,
    const std::string_view& target_name) {
  for (auto pldit = packages_list_decoder.packages(); pldit; ++pldit) {
    PackagesList_PackageInfo_Decoder info_decoder(pldit->data(), pldit->size());

    if (info_decoder.has_name() &&
        NameEquals(target_name, info_decoder.name())) {
      PackageInfo info(info_decoder.name().ToStdString(), info_decoder.uid());
      return info;
    }
  }

  return std::nullopt;
}

}  // namespace

base::Status FindPackageInfo(Context* context, std::string* raw_buffer) {
  if (context->package_name.empty()) {
    return base::ErrStatus("Missing component: context.process");
  }

  // This primitive writes package_info. If there is already a value, the
  // primitive order of operations is invalid (e.g. redundant primitives).
  if (context->package_info.has_value()) {
    return base::ErrStatus("Unexpected component: context.package_info");
  }

  Trace_Decoder trace_decoder(*raw_buffer);

  for (auto pid = trace_decoder.packet(); pid; ++pid) {
    TracePacket_Decoder packet_decoder(pid->as_bytes());

    if (!packet_decoder.has_packages_list()) {
      continue;
    }

    PackagesList_Decoder packages_list_decoder(packet_decoder.packages_list());

    const auto package_info =
        FindPackage(packages_list_decoder, context->package_name);

    if (package_info.has_value()) {
      context->package_info = package_info;
      return base::OkStatus();
    }
  }

  return base::ErrStatus("Failed to set context.package_info");
}

}  // namespace perfetto::trace_redaction
