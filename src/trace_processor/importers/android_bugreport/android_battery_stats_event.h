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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_ANDROID_BUGREPORT_ANDROID_BATTERY_STATS_EVENT_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_ANDROID_BUGREPORT_ANDROID_BATTERY_STATS_EVENT_H_

#include <cstdint>
#include <cstring>
#include <optional>

#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/containers/string_pool.h"

namespace perfetto ::trace_processor {

struct alignas(8) AndroidBatteryStatsEvent {
  enum class EventType : int32_t {
    kNull,
    kHistoryEvent,
    kHistoryState,
  };

  enum class HistoryEventFlag : int32_t {
    kNull,
    kEventFlagStart,
    kEventFlagFinish,
  };

  enum class HistoryItemType : int32_t {
    kNull,
    kProc,
    kFg,
    kTop,
    kSync,
    kWakeLockIn,
    kJob,
    kUser,
    kUserFg,
    kConn,
    kActive,
    kPkgInst,
    kPkgUnin,
    kAlarm,
    kStats,
    kPkgInactive,
    kPkgActive,
    kTmpWhitelist,
    kScreenWake,
    kWakeupAp,
    kLongWake,
    kEstCapacity,

    // States
    kRunning,
    kWakeLock,
    kSensor,
    kGps,
    kWifiFullLock,
    kWifiScan,
    kWifiMulticast,
    kWifiRadio,
    kMobileRadio,
    kPhoneScanning,
    kAudio,
    kScreen,
    kPlugged,
    kScreenDoze,
    kDataConn,
    kPhoneState,
    kPhoneSignalStrength,
    kBrightness,
    kPowerSave,
    kVideo,
    kWifiRunning,
    kWifi,
    kFlashlight,
    kDeviceIdle,
    kCharging,
    kUsbData,
    kPhoneInCall,
    kBluetooth,
    kWifiSignalStrength,
    kWifiSuppl,
    kCamera,
    kBleScan,
    kCellularHighTxPower,
    kGpsSignalQuality,
    kNrState

  };

  EventType event_type = EventType::kNull;
  HistoryEventFlag event_flag = HistoryEventFlag::kNull;
  HistoryItemType item_type;

  std::string string_value;
  uint64_t int_value;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_ANDROID_BUGREPORT_ANDROID_BATTERY_STATS_EVENT_H_
