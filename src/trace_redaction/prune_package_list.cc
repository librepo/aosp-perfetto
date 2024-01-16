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

#include "prune_package_list.h"

#include <iostream>

#include "../../out/default/gen/protos/perfetto/trace/android/packages_list.gen.h"
#include "../../out/default/gen/protos/perfetto/trace/android/packages_list.pbzero.h"
#include "../../out/default/gen/protos/perfetto/trace/trace_packet.gen.h"
#include "../../out/default/gen/protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {

namespace {

using TracePacket = protos::pbzero::TracePacket;
using PackagesList = protos::pbzero::PackagesList;

// Removes all packages from the package list that don't match the target uid.
// This assumes that all proto fields exist. The caller is responsible for
// ensuring they exist.
base::Status Prune(uint64_t expected_uid, std::string* packet_buffer) {
  protos::gen::TracePacket packet;
  packet.ParseFromString(*packet_buffer);

  auto* list = packet.mutable_packages_list()->mutable_packages();

  list->erase(
      std::remove_if(
          list->begin(), list->end(),
          [expected_uid](const protos::gen::PackagesList::PackageInfo& info) {
            return info.uid() != expected_uid;
          }),
      list->end());

  packet_buffer->assign(packet.SerializeAsString());

  return base::OkStatus();
}

}  // namespace

PrunePackageList::PrunePackageList() = default;
PrunePackageList::~PrunePackageList() = default;

base::Status PrunePackageList::Invoke(const Context& context,
                                      std::string* packet_buffer) const {
  if (!context.package_uid.has_value()) {
    return base::ErrStatus("PrunePackageList: missing package uid.");
  }

  const TracePacket::Decoder packet_decoder(*packet_buffer);

  if (!packet_decoder.has_packages_list()) {
    return base::OkStatus();
  }

  const PackagesList::Decoder pkg_list_decoder(packet_decoder.packages_list());

  if (!pkg_list_decoder.has_packages()) {
    return base::OkStatus();
  }

  return Prune(context.package_uid.value(), packet_buffer);
}

}  // namespace perfetto::trace_redaction
