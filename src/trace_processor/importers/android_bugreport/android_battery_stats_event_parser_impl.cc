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

#include "src/trace_processor/importers/android_bugreport/android_battery_stats_event_parser_impl.h"

#include <cstdint>
#include <utility>

#include "src/trace_processor/importers/android_bugreport/android_battery_stats_event.h"
#include "src/trace_processor/importers/common/async_track_set_tracker.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/tables/android_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto::trace_processor {

namespace {
static const std::unordered_map<AndroidBatteryStatsEvent::HistoryItemType,
                                const std::string>
    enum_to_full_name = {
        // Events
        {AndroidBatteryStatsEvent::HistoryItemType::kNull, "null"},
        {AndroidBatteryStatsEvent::HistoryItemType::kProc, "proc"},
        {AndroidBatteryStatsEvent::HistoryItemType::kFg, "fg"},
        {AndroidBatteryStatsEvent::HistoryItemType::kTop, "top"},
        {AndroidBatteryStatsEvent::HistoryItemType::kSync, "sync"},
        {AndroidBatteryStatsEvent::HistoryItemType::kWakeLockIn,
         "wake_lock_in"},
        {AndroidBatteryStatsEvent::HistoryItemType::kJob, "job"},
        {AndroidBatteryStatsEvent::HistoryItemType::kUser, "user"},
        {AndroidBatteryStatsEvent::HistoryItemType::kUserFg, "userfg"},
        {AndroidBatteryStatsEvent::HistoryItemType::kConn, "conn"},
        {AndroidBatteryStatsEvent::HistoryItemType::kActive, "active"},
        {AndroidBatteryStatsEvent::HistoryItemType::kPkgInst, "pkginst"},
        {AndroidBatteryStatsEvent::HistoryItemType::kPkgUnin, "pkgunin"},
        {AndroidBatteryStatsEvent::HistoryItemType::kAlarm, "alarm"},
        {AndroidBatteryStatsEvent::HistoryItemType::kStats, "stats"},
        {AndroidBatteryStatsEvent::HistoryItemType::kPkgInactive,
         "pkginactive"},
        {AndroidBatteryStatsEvent::HistoryItemType::kPkgActive, "pkgactive"},
        {AndroidBatteryStatsEvent::HistoryItemType::kTmpWhitelist,
         "tmpwhitelist"},
        {AndroidBatteryStatsEvent::HistoryItemType::kScreenWake, "screenwake"},
        {AndroidBatteryStatsEvent::HistoryItemType::kWakeupAp, "wakeupap"},
        {AndroidBatteryStatsEvent::HistoryItemType::kLongWake, "longwake"},
        {AndroidBatteryStatsEvent::HistoryItemType::kEstCapacity,
         "est_capacity"},
        // States
        {AndroidBatteryStatsEvent::HistoryItemType::kRunning, "running"},
        {AndroidBatteryStatsEvent::HistoryItemType::kWakeLock, "wake_lock"},
        {AndroidBatteryStatsEvent::HistoryItemType::kSensor, "sensor"},
        {AndroidBatteryStatsEvent::HistoryItemType::kGps, "gps"},
        {AndroidBatteryStatsEvent::HistoryItemType::kWifiFullLock,
         "wifi_full_lock"},
        {AndroidBatteryStatsEvent::HistoryItemType::kWifiScan, "wifi_scan"},
        {AndroidBatteryStatsEvent::HistoryItemType::kWifiMulticast,
         "wifi_multicast"},
        {AndroidBatteryStatsEvent::HistoryItemType::kWifiRadio, "wifi_radio"},
        {AndroidBatteryStatsEvent::HistoryItemType::kMobileRadio,
         "mobile_radio"},
        {AndroidBatteryStatsEvent::HistoryItemType::kPhoneScanning,
         "phone_scanning"},
        {AndroidBatteryStatsEvent::HistoryItemType::kAudio, "audio"},
        {AndroidBatteryStatsEvent::HistoryItemType::kScreen, "screen"},
        {AndroidBatteryStatsEvent::HistoryItemType::kPlugged, "plugged"},
        {AndroidBatteryStatsEvent::HistoryItemType::kScreenDoze, "screen_doze"},
        {AndroidBatteryStatsEvent::HistoryItemType::kDataConn, "data_conn"},
        {AndroidBatteryStatsEvent::HistoryItemType::kPhoneState, "phone_state"},
        {AndroidBatteryStatsEvent::HistoryItemType::kPhoneSignalStrength,
         "phone_signal_strength"},
        {AndroidBatteryStatsEvent::HistoryItemType::kBrightness, "brightness"},
        {AndroidBatteryStatsEvent::HistoryItemType::kPowerSave, "power_save"},
        {AndroidBatteryStatsEvent::HistoryItemType::kVideo, "video"},
        {AndroidBatteryStatsEvent::HistoryItemType::kWifiRunning,
         "wifi_running"},
        {AndroidBatteryStatsEvent::HistoryItemType::kWifi, "wifi"},
        {AndroidBatteryStatsEvent::HistoryItemType::kFlashlight, "flashlight"},
        {AndroidBatteryStatsEvent::HistoryItemType::kDeviceIdle, "device_idle"},
        {AndroidBatteryStatsEvent::HistoryItemType::kCharging, "charging"},
        {AndroidBatteryStatsEvent::HistoryItemType::kUsbData, "usb_data"},
        {AndroidBatteryStatsEvent::HistoryItemType::kPhoneInCall,
         "phone_in_call"},
        {AndroidBatteryStatsEvent::HistoryItemType::kBluetooth, "bluetooth"},
        {AndroidBatteryStatsEvent::HistoryItemType::kWifiSignalStrength,
         "wifi_signal_strength"},
        {AndroidBatteryStatsEvent::HistoryItemType::kWifiSuppl, "wifi_suppl"},
        {AndroidBatteryStatsEvent::HistoryItemType::kCamera, "camera"},
        {AndroidBatteryStatsEvent::HistoryItemType::kBleScan, "ble_scan"},
        {AndroidBatteryStatsEvent::HistoryItemType::kCellularHighTxPower,
         "cellular_high_tx_power"},
        {AndroidBatteryStatsEvent::HistoryItemType::kGpsSignalQuality,
         "gps_signal_quality"},
        {AndroidBatteryStatsEvent::HistoryItemType::kNrState, "nr_state"}};

}  // namespace

AndroidBatteryStatsEventParserImpl::~AndroidBatteryStatsEventParserImpl() =
    default;

void AndroidBatteryStatsEventParserImpl::ParseAndroidBatteryStatsEvent(
    int64_t ts,
    AndroidBatteryStatsEvent event) {
  const std::string item_name = enum_to_full_name.at(event.item_type);
  switch (event.event_type) {
    case AndroidBatteryStatsEvent::EventType::kHistoryState: {
      StringId track_name_id = context_->storage->InternString(
          std::string("battery_stats.").append(item_name));
      TrackId track = context_->track_tracker->LegacyInternGlobalCounterTrack(
          TrackTracker::Group::kPower, track_name_id);
      context_->event_tracker->PushCounter(
          ts, static_cast<double>(event.int_value), track);
      return;
    }
    case AndroidBatteryStatsEvent::EventType::kHistoryEvent: {
      std::string prefix;
      switch (event.event_flag) {
        case AndroidBatteryStatsEvent::HistoryEventFlag::kEventFlagStart:
          prefix = "+";
          break;
        case AndroidBatteryStatsEvent::HistoryEventFlag::kEventFlagFinish:
          prefix = "-";
          break;
        case AndroidBatteryStatsEvent::HistoryEventFlag::kNull:
          prefix = "";
          break;
      }
      StringId track_name_id = context_->storage->InternString(
          std::string("battery_stats.").append(item_name));

      auto uid = static_cast<int64_t>(event.int_value);
      const std::string slice_name = prefix.append(item_name)
                                         .append("=")
                                         .append(std::to_string(uid))
                                         .append(":")
                                         .append(event.string_value);
      StringId name_id = context_->storage->InternString(slice_name);
      AsyncTrackSetTracker::TrackSetId track_set_id =
          context_->async_track_set_tracker->InternGlobalTrackSet(
              track_name_id);
      TrackId track_id =
          context_->async_track_set_tracker->Scoped(track_set_id, ts, 0);
      context_->slice_tracker->Scoped(ts, track_id, kNullStringId, name_id, 0);
      return;
    }
    case AndroidBatteryStatsEvent::EventType::kNull: {
      // Invalid event. Do nothing.
    }
  }
}

}  // namespace perfetto::trace_processor