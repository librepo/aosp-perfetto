/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/trace_processor/kvm/kvm_guest_tracker.h"
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"

namespace perfetto {
namespace trace_processor {

void KvmGuestTracker::UpdateGuestTscOffset(uint32_t guest_id,
                                           int64_t tsc_offset) {
  guest_info_map_[guest_id].tsc_offset = tsc_offset;
}

void KvmGuestTracker::UpdateGuestTscKhz(uint32_t guest_id, uint32_t tsc_khz) {
  guest_info_map_[guest_id].tsc_khz = tsc_khz;
}

void KvmGuestTracker::UpdateGuestTscSnapshot(uint32_t guest_id,
                                             int64_t tsc,
                                             int64_t boot_time_ns) {
  guest_info_map_[guest_id].tsc_snapshots.emplace_back(tsc, boot_time_ns);
}

void KvmGuestTracker::UpdateHostTscSnapshot(int64_t tsc, int64_t boot_time_ns) {
  host_tsc_snapshots.emplace_back(tsc, boot_time_ns);
}

base::Optional<int64_t> KvmGuestTracker::GetGuestClockOffsetNs(
    uint32_t guest_id) {
  if (guest_info_map_.find(guest_id) == guest_info_map_.end())
    return base::nullopt;
  if (host_tsc_snapshots.empty())
    return base::nullopt;
  const auto& guest_info = guest_info_map_[guest_id];
  if (guest_info.tsc_offset == 0 || guest_info.tsc_khz == 0 ||
      guest_info.tsc_snapshots.empty())
    return base::nullopt;

  const auto& guest_snapshot = guest_info.tsc_snapshots[0];
  const auto& host_snapshot =
      host_tsc_snapshots[0];  // TODO Support multiple snapshots.
  int64_t host_tsc_in_guest = host_snapshot.first + guest_info.tsc_offset;
  PERFETTO_DCHECK(host_tsc_in_guest > 0);

  int64_t delta_tsc = host_tsc_in_guest - guest_snapshot.first;
  int64_t delta_ns = delta_tsc * 1000000 / (guest_info.tsc_khz);
  int64_t host_boottime_in_guest = guest_snapshot.second + delta_ns;

  return host_boottime_in_guest - host_snapshot.second;
}

uint32_t KvmGuestTracker::GetCpuOffsetForCurrentPacket() {
  constexpr uint32_t kCpuOffsetForContextId = 100;
  if (!current_packet_data)
    return 0;  // No offset.

  if (!current_packet_data->has_machine_id())
    return 0;

  return current_packet_data->machine_id() * kCpuOffsetForContextId;
}

int64_t KvmGuestTracker::GetClockOffsetForCurrentPacket() {
  if (!current_packet_data)
    return 0;  // No offset.
  auto offset = GetGuestClockOffsetNs(current_packet_data->machine_id());
  if (!offset)
    return 0;
  return *offset;
}

uint32_t KvmGuestTracker::GetMachineIdForCurrentPacket() {
  if (!current_packet_data || !current_packet_data->has_machine_id())
    return 0;  // No offset.
  return current_packet_data->machine_id();
}

}  // namespace trace_processor
}  // namespace perfetto
