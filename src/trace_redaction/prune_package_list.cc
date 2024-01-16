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

#include "src/trace_redaction/prune_package_list.h"

#include "protos/perfetto/trace/android/packages_list.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"

namespace perfetto::trace_redaction {

PrunePackageList::PrunePackageList() = default;
PrunePackageList::~PrunePackageList() = default;

base::StatusOr<Transforming> PrunePackageList::Transform(const Context& context, protos::gen::TracePacket* packet) const {
  if (!context.package_uid.has_value()) {
    return base::ErrStatus("PrunePackageList: missing package uid.");
  }

  if (!packet->has_packages_list()) {
    return Transforming::kContinue;
  }

  auto* packages = packet->mutable_packages_list()->mutable_packages();
  auto uid = context.package_uid.value();

  // Remove all entries that don't match the uid. After this, one or more
  // packages will be left in the list (multiple packages can share a uid).
  packages->erase(
      std::remove_if(
          packages->begin(), packages->end(),
          [uid](const protos::gen::PackagesList::PackageInfo& info) {
            return info.uid() != uid;
          }),
      packages->end());

  return Transforming::kContinue;
}

}  // namespace perfetto::trace_redaction
