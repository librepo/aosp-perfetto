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
#include <string_view>
#include <vector>

#include "protos/perfetto/trace/android/packages_list.gen.h"
#include "protos/perfetto/trace/trace.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"

namespace perfetto::trace_redaction {
namespace {

bool CharEquals(char l, char r) {
  return std::tolower(l) == std::tolower(r);
}

bool StringEquals(const std::string_view& l, const std::string_view& r) {
  return std::equal(l.cbegin(), l.cend(), r.cbegin(), r.cend(), CharEquals);
}

/**
 * Returns the index of the first entry in `package` with a name equal to
 * `target_name`. Search is case insensitive.
 *
 * @param packages Packages to search through.
 * @param target_name The target package's name.
 * @return Index of the first matching entry. -1 otherwise.
 */
std::optional<protos::gen::PackagesList_PackageInfo> FindPackage(
    const std::vector<protos::gen::PackagesList_PackageInfo>& packages,
    const std::string_view& target_name) {
  for (const auto& info : packages) {
    if (info.has_name() && StringEquals(target_name, info.name())) {
      return info;
    }
  }

  return std::nullopt;
}

}  // namespace

/**
 * Go through all track packets to find package information matching the
 * package `context->package_name`.
 */
base::Status FindPackageInfo(Context* context, protos::gen::Trace* trace) {
  if (context->package_name.empty()) {
    return base::ErrStatus("Missing component: context.process");
  }

  // This primitive writes package_info. If there is already a value, the
  // primitive order of operations is invalid (e.g. redundant primitives).
  if (context->package_info.has_value()) {
    return base::ErrStatus("Unexpected component: context.package_info");
  }

  const std::string& target_package_name = context->package_name;

  for (const auto& packet : trace->packet()) {
    if (!packet.has_packages_list()) {
      continue;
    }

    const auto& packages = packet.packages_list().packages();
    const auto found = FindPackage(packages, target_package_name);

    if (found == std::nullopt) {
      continue;
    }

    context->package_info.emplace(found->name(), found->uid());
    return base::OkStatus();
  }

  return base::ErrStatus("Failed to set context.package_info");
}

}  // namespace perfetto::trace_redaction
