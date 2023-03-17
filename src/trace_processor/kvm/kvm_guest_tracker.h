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

#ifndef SRC_TRACE_PROCESSOR_KVM_KVM_GUEST_TRACKER_H_
#define SRC_TRACE_PROCESSOR_KVM_KVM_GUEST_TRACKER_H_

#include <unordered_map>
#include <utility>
#include <vector>

#include "perfetto/ext/base/optional.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {
namespace trace_processor {
class KvmGuestTracker {
 public:
  KvmGuestTracker() = default;
  ~KvmGuestTracker() = default;

  // TODO Need to support TSC scaling.
  void UpdateGuestTscOffset(uint32_t guest_id, int64_t tsc_offset);
  void UpdateGuestTscKhz(uint32_t guest_id, uint32_t tsc_khz);

  void UpdateGuestTscSnapshot(uint32_t guest_id,
                              int64_t tsc,
                              int64_t boot_time_ns);
  void UpdateHostTscSnapshot(int64_t tsc, int64_t boot_time_ns);

  base::Optional<int64_t> GetGuestClockOffsetNs(uint32_t guest_id);

  // HACK! This lets tp see through layers and see the current trace packet
  // data.
  protos::pbzero::TracePacket::Decoder* current_packet_data;
  int64_t GetClockOffsetForCurrentPacket();
  uint32_t GetCpuOffsetForCurrentPacket();
  uint32_t GetMachineIdForCurrentPacket();

  class ScopedRestoreCurrentPacketData {
   public:
    explicit ScopedRestoreCurrentPacketData(
        KvmGuestTracker* outer,
        protos::pbzero::TracePacket::Decoder* saved_packet_data)
        : outer_(outer), saved_packet_data_(saved_packet_data) {}
    ScopedRestoreCurrentPacketData(ScopedRestoreCurrentPacketData&& other) =
        default;
    ~ScopedRestoreCurrentPacketData() {
      outer_->current_packet_data = saved_packet_data_;
    }

   private:
    KvmGuestTracker* outer_;
    protos::pbzero::TracePacket::Decoder* saved_packet_data_;
  };

  ScopedRestoreCurrentPacketData ScopedSetCuurentCurrentPacketData(
      protos::pbzero::TracePacket::Decoder* packet_data) {
    ScopedRestoreCurrentPacketData scope(this, current_packet_data);
    current_packet_data = packet_data;
    return scope;
  }

 private:
  using TscSnapshot = std::pair<int64_t, int64_t>;

  struct GuestInfo {
    int64_t tsc_offset = 0;
    // TODO TSC sacling params.
    uint32_t tsc_khz = 0;
    // FIXME This should be a vector for periodic snapshots in the guest.
    std::vector<TscSnapshot> tsc_snapshots;  // TSC, CLOCK_BOOTTIME
  };

  // FIXME Should be a veccotr for periodic snapshots in the host.
  std::vector<TscSnapshot> host_tsc_snapshots;
  std::unordered_map<uint32_t, GuestInfo> guest_info_map_;
  KvmGuestTracker(const KvmGuestTracker& other) = delete;
  KvmGuestTracker(KvmGuestTracker&& other) = delete;
};
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_KVM_KVM_GUEST_TRACKER_H_
