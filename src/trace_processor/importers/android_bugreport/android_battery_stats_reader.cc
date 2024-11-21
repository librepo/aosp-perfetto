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

#include "src/trace_processor/importers/android_bugreport/android_battery_stats_reader.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

#include "perfetto/base/status.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/string_utils.h"
#include "protos/perfetto/common/android_log_constants.pbzero.h"
#include "protos/perfetto/trace/clock_snapshot.pbzero.h"
#include "src/trace_processor/importers/android_bugreport/android_battery_stats_event.h"
#include "src/trace_processor/importers/common/clock_converter.h"
#include "src/trace_processor/importers/common/clock_tracker.h"
#include "src/trace_processor/sorter/trace_sorter.h"
#include "src/trace_processor/storage/stats.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::trace_processor {

namespace {
// Mappings of all the event checkin names from BatteryStats.java
static const std::unordered_map<base::StringView,
                                AndroidBatteryStatsEvent::HistoryItemType>
    checkin_event_name_to_enum{
        {"Enl", AndroidBatteryStatsEvent::HistoryItemType::kNull},
        {"Epr", AndroidBatteryStatsEvent::HistoryItemType::kProc},
        {"Efg", AndroidBatteryStatsEvent::HistoryItemType::kFg},
        {"Etp", AndroidBatteryStatsEvent::HistoryItemType::kTop},
        {"Esy", AndroidBatteryStatsEvent::HistoryItemType::kSync},
        {"Ewl", AndroidBatteryStatsEvent::HistoryItemType::kWakeLockIn},
        {"Ejb", AndroidBatteryStatsEvent::HistoryItemType::kJob},
        {"Eur", AndroidBatteryStatsEvent::HistoryItemType::kUser},
        {"Euf", AndroidBatteryStatsEvent::HistoryItemType::kUserFg},
        {"Ecn", AndroidBatteryStatsEvent::HistoryItemType::kConn},
        {"Eac", AndroidBatteryStatsEvent::HistoryItemType::kActive},
        {"Epi", AndroidBatteryStatsEvent::HistoryItemType::kPkgInst},
        {"Epu", AndroidBatteryStatsEvent::HistoryItemType::kPkgUnin},
        {"Eal", AndroidBatteryStatsEvent::HistoryItemType::kAlarm},
        {"Est", AndroidBatteryStatsEvent::HistoryItemType::kStats},
        {"Eai", AndroidBatteryStatsEvent::HistoryItemType::kPkgInactive},
        {"Eaa", AndroidBatteryStatsEvent::HistoryItemType::kPkgActive},
        {"Etw", AndroidBatteryStatsEvent::HistoryItemType::kTmpWhitelist},
        {"Esw", AndroidBatteryStatsEvent::HistoryItemType::kScreenWake},
        {"Ewa", AndroidBatteryStatsEvent::HistoryItemType::kWakeupAp},
        {"Elw", AndroidBatteryStatsEvent::HistoryItemType::kLongWake},
        {"Eec", AndroidBatteryStatsEvent::HistoryItemType::kEstCapacity},
    };

struct StateStringTranslationInfo {
  AndroidBatteryStatsEvent::HistoryItemType item_type;
  std::unordered_map<base::StringView, uint64_t> short_string_to_value;
};

// Mappings of all the state checkin names from BatteryStats.java and their
// corresponding value mappings
static const std::unordered_map<base::StringView, StateStringTranslationInfo>
    checkin_state_name_to_enum_and_values{
        {"r", {AndroidBatteryStatsEvent::HistoryItemType::kRunning, {}}},
        {"w", {AndroidBatteryStatsEvent::HistoryItemType::kWakeLock, {}}},
        {"s", {AndroidBatteryStatsEvent::HistoryItemType::kSensor, {}}},
        {"g", {AndroidBatteryStatsEvent::HistoryItemType::kGps, {}}},
        {"Wl", {AndroidBatteryStatsEvent::HistoryItemType::kWifiFullLock, {}}},
        {"Ws", {AndroidBatteryStatsEvent::HistoryItemType::kWifiScan, {}}},
        {"Wm", {AndroidBatteryStatsEvent::HistoryItemType::kWifiMulticast, {}}},
        {"Wr", {AndroidBatteryStatsEvent::HistoryItemType::kWifiRadio, {}}},
        {"Pr", {AndroidBatteryStatsEvent::HistoryItemType::kMobileRadio, {}}},
        {"Psc",
         {AndroidBatteryStatsEvent::HistoryItemType::kPhoneScanning, {}}},
        {"a", {AndroidBatteryStatsEvent::HistoryItemType::kAudio, {}}},
        {"S", {AndroidBatteryStatsEvent::HistoryItemType::kScreen, {}}},
        {"BP", {AndroidBatteryStatsEvent::HistoryItemType::kPlugged, {}}},
        {"Sd", {AndroidBatteryStatsEvent::HistoryItemType::kScreenDoze, {}}},
        {"Pcn",
         {AndroidBatteryStatsEvent::HistoryItemType::kDataConn,
          {
              {"oos", 0},     {"gprs", 1},      {"edge", 2},   {"umts", 3},
              {"cdma", 4},    {"evdo_0", 5},    {"evdo_A", 6}, {"1xrtt", 7},
              {"hsdpa", 8},   {"hsupa", 9},     {"hspa", 10},  {"iden", 11},
              {"evdo_b", 12}, {"lte", 13},      {"ehrpd", 14}, {"hspap", 15},
              {"gsm", 16},    {"td_scdma", 17}, {"iwlan", 18}, {"lte_ca", 19},
              {"nr", 20},     {"emngcy", 21},   {"other", 22},
          }}},
        {"Pst",
         {AndroidBatteryStatsEvent::HistoryItemType::kPhoneState,
          {
              {"in", 0},
              {"out", 1},
              {"em", 2},
              {"off", 3},
          }}},
        {"Pss",
         {AndroidBatteryStatsEvent::HistoryItemType::kPhoneSignalStrength, {}}},
        {"Sb", {AndroidBatteryStatsEvent::HistoryItemType::kBrightness, {}}},
        {"ps", {AndroidBatteryStatsEvent::HistoryItemType::kPowerSave, {}}},
        {"v", {AndroidBatteryStatsEvent::HistoryItemType::kVideo, {}}},
        {"Ww", {AndroidBatteryStatsEvent::HistoryItemType::kWifiRunning, {}}},
        {"W", {AndroidBatteryStatsEvent::HistoryItemType::kWifi, {}}},
        {"fl", {AndroidBatteryStatsEvent::HistoryItemType::kFlashlight, {}}},
        {"di",
         {AndroidBatteryStatsEvent::HistoryItemType::kDeviceIdle,
          {
              {"off", 0},
              {"light", 1},
              {"full", 2},
              {"???", 3},
          }}},
        {"ch", {AndroidBatteryStatsEvent::HistoryItemType::kCharging, {}}},
        {"Ud", {AndroidBatteryStatsEvent::HistoryItemType::kUsbData, {}}},
        {"Pcl", {AndroidBatteryStatsEvent::HistoryItemType::kPhoneInCall, {}}},
        {"b", {AndroidBatteryStatsEvent::HistoryItemType::kBluetooth, {}}},
        {"Wss",
         {AndroidBatteryStatsEvent::HistoryItemType::kWifiSignalStrength, {}}},
        {"Wsp",
         {AndroidBatteryStatsEvent::HistoryItemType::kWifiSuppl,
          {
              {"inv", 0},
              {"dsc", 1},
              {"dis", 2},
              {"inact", 3},
              {"scan", 4},
              {"auth", 5},
              {"ascing", 6},
              {"asced", 7},
              {"4-way", 8},
              {"group", 9},
              {"compl", 10},
              {"dorm", 11},
              {"uninit", 12},
          }}},
        {"ca", {AndroidBatteryStatsEvent::HistoryItemType::kCamera, {}}},
        {"bles", {AndroidBatteryStatsEvent::HistoryItemType::kBleScan, {}}},
        {"Chtp",
         {AndroidBatteryStatsEvent::HistoryItemType::kCellularHighTxPower, {}}},
        {"Gss",
         {AndroidBatteryStatsEvent::HistoryItemType::kGpsSignalQuality,
          {
              {"poor", 0},
              {"good", 1},
              {"none", 2},
          }}},
        {"nrs", {AndroidBatteryStatsEvent::HistoryItemType::kNrState, {}}}};

base::StatusOr<AndroidBatteryStatsEvent::HistoryItemType> getEventFromShortName(
    base::StringView short_name) {
  auto result = checkin_event_name_to_enum.find(short_name);
  if (result == checkin_event_name_to_enum.end()) {
    return base::ErrStatus("Failed to find historty event name mapping");
  }
  return result->second;
}

base::StatusOr<AndroidBatteryStatsEvent::HistoryItemType>
getStateAndValueFromShortName(base::StringView state_short_name,
                              base::StringView value_short_name,
                              uint64_t* value_out) {
  auto result = checkin_state_name_to_enum_and_values.find(state_short_name);
  if (result == checkin_state_name_to_enum_and_values.end()) {
    return base::ErrStatus("Failed to find state short to long name mapping");
  }

  StateStringTranslationInfo translation_info = result->second;

  // If caller isn't requesting a value, just reutnr the item type.
  if (value_out == nullptr) {
    return translation_info.item_type;
  }

  // If the value short name is already a number, just do a direct conversion
  std::optional<uint64_t> possible_int_value =
      base::StringToUInt64(value_short_name.ToStdString());
  if (possible_int_value.has_value()) {
    *value_out = possible_int_value.value();
    return translation_info.item_type;
  }
  // value has a non-numerical string, so translate it
  auto short_name_mapping =
      translation_info.short_string_to_value.find(value_short_name);
  if (short_name_mapping == translation_info.short_string_to_value.end()) {
    return base::ErrStatus("Failed to translate value for state");
  }
  *value_out = short_name_mapping->second;
  return translation_info.item_type;
}

base::StringView NextCSVItem(base::StringView& csv_line, char separator = ',') {
  size_t comma_index = csv_line.find(separator);
  base::StringView next_item;
  if (comma_index == base::StringView::npos) {
    next_item = csv_line;
    csv_line = "";
  } else {
    next_item = csv_line.substr(0, comma_index);
    csv_line = csv_line.substr(comma_index + 1);
  }
  return next_item;
}

base::StatusOr<uint64_t> StringToStatusOrUInt64(base::StringView str) {
  std::optional<uint64_t> possible_result =
      base::StringToUInt64(str.ToStdString());
  if (!possible_result.has_value()) {
    return base::ErrStatus("Failed to convert string to uint64_t");
  }
  return possible_result.value();
}
}  // namespace

AndroidBatteryStatsReader::AndroidBatteryStatsReader(
    TraceProcessorContext* context)
    : context_(context) {}

AndroidBatteryStatsReader::~AndroidBatteryStatsReader() = default;

util::Status AndroidBatteryStatsReader::ParseLine(base::StringView line) {
  // consume the legacy version number which we expect to be at the start of
  // every line.
  if (NextCSVItem(line) != "9") {
    return base::ErrStatus("Unexpected start of battery stats checkin line");
  }

  const base::StringView possible_event_type = NextCSVItem(line);
  if (possible_event_type == "hsp") {
    ASSIGN_OR_RETURN(uint64_t index, StringToStatusOrUInt64(NextCSVItem(line)));
    if (hsp_items_.size() != index) {
      return base::ErrStatus("Unexpected HSP index.");
    }
    const std::optional<int32_t> possible_uid =
        base::StringToInt32(NextCSVItem(line).ToStdString());
    const base::StringView hsp_string = NextCSVItem(line);
    hsp_items_.push_back({possible_uid.value(), hsp_string.ToStdString()});
  } else if (possible_event_type == "h") {
    const base::StringView time_adjustment_marker = ":TIME:";
    const base::StringView possible_timestamp = NextCSVItem(line);
    size_t time_marker_index = possible_timestamp.find(time_adjustment_marker);
    if (time_marker_index != base::StringView::npos) {
      // Special case timestamp adjustment event.
      ASSIGN_OR_RETURN(current_timestamp_ms_,
                       StringToStatusOrUInt64(possible_timestamp.substr(
                           time_marker_index + time_adjustment_marker.size())));
      return base::OkStatus();
    } else {
      ASSIGN_OR_RETURN(uint64_t parsed_timestamp_delta,
                       StringToStatusOrUInt64(possible_timestamp));
      current_timestamp_ms_ += parsed_timestamp_delta;
      for (base::StringView item = NextCSVItem(line); !item.empty();
           item = NextCSVItem(line)) {
        RETURN_IF_ERROR(ProcessItemStr(item));
      }
    }
  } else {
    // TODO Implement UID parsing and other kinds of events.
  }

  return base::OkStatus();
}

util::Status AndroidBatteryStatsReader::ProcessItemStr(base::StringView item) {
  base::StringView key = NextCSVItem(item, '=');
  const base::StringView value = item;

  AndroidBatteryStatsEvent event;
  if (key.StartsWith("+E") || key.StartsWith("-E") || key.StartsWith("E")) {
    // Process a history event
    event.event_type = AndroidBatteryStatsEvent::EventType::kHistoryEvent;
    switch (key.at(0)) {
      case '+':
        event.event_flag =
            AndroidBatteryStatsEvent::HistoryEventFlag::kEventFlagStart;
        key = key.substr(1);
        break;
      case '-':
        event.event_flag =
            AndroidBatteryStatsEvent::HistoryEventFlag::kEventFlagFinish;
        key = key.substr(1);
        break;
      default:
        event.event_flag = AndroidBatteryStatsEvent::HistoryEventFlag::kNull;
    }

    ASSIGN_OR_RETURN(uint64_t hsp_index, StringToStatusOrUInt64(value));
    auto history_string_pool_item = hsp_items_[hsp_index];
    event.int_value = history_string_pool_item.uid;
    event.string_value = history_string_pool_item.str;

    ASSIGN_OR_RETURN(event.item_type, getEventFromShortName(key));
    return ProcessEvent(std::chrono::milliseconds(current_timestamp_ms_),
                        std::move(event));
  } else if ((key.StartsWith("+") || key.StartsWith("-")) && value.empty()) {
    // Process a history state of the form "+state" or "-state"
    event.event_type = event.event_type =
        AndroidBatteryStatsEvent::EventType::kHistoryState;
    ASSIGN_OR_RETURN(event.item_type,
                     getStateAndValueFromShortName(key.substr(1), "", nullptr));

    // To match behavior of the battery stats atrace implementation, avoid
    // including Wakelock events in the trace
    if (event.item_type ==
        AndroidBatteryStatsEvent::HistoryItemType::kWakeLock) {
      return base::OkStatus();
    }
    event.int_value = (key.at(0) == '+') ? 1 : 0;
    return ProcessEvent(std::chrono::milliseconds(current_timestamp_ms_),
                        std::move(event));
  } else if (!key.StartsWith("+") && !key.StartsWith("-") && !value.empty()) {
    // process history state of form "state=12345" or "state=abcde"
    event.event_type = event.event_type =
        AndroidBatteryStatsEvent::EventType::kHistoryState;
    ASSIGN_OR_RETURN(event.item_type, getStateAndValueFromShortName(
                                          key, value, &event.int_value));
    return ProcessEvent(std::chrono::milliseconds(current_timestamp_ms_),
                        std::move(event));
  } else {
    return base::ErrStatus("Unhandled event");
  }
}

util::Status AndroidBatteryStatsReader::ProcessEvent(
    std::chrono::nanoseconds event_ts,
    AndroidBatteryStatsEvent event) {
  return SendToSorter(event_ts, std::move(event));
}

util::Status AndroidBatteryStatsReader::SendToSorter(
    std::chrono::nanoseconds event_ts,
    AndroidBatteryStatsEvent event) {
  ASSIGN_OR_RETURN(
      int64_t trace_ts,
      context_->clock_tracker->ToTraceTime(
          protos::pbzero::ClockSnapshot::Clock::REALTIME, event_ts.count()));
  context_->sorter->PushAndroidBatteryStatsEvent(trace_ts, std::move(event));
  return base::OkStatus();
}

void AndroidBatteryStatsReader::EndOfStream(base::StringView) {}

}  // namespace perfetto::trace_processor
