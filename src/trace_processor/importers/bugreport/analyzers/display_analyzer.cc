/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include "src/trace_processor/importers/bugreport/analyzers/display_analyzer.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/importers/bugreport/log_range.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/proto/async_track_set_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"

#include <regex>

namespace perfetto {
namespace trace_processor {

static base::StringView PowerModeToString(base::StringView modeStr) {
  constexpr uint32_t kOff = 0;
  constexpr uint32_t kDoze = 1;
  constexpr uint32_t kOn = 2;
  constexpr uint32_t kDozeSuspend = 3;
  constexpr uint32_t kOnSuspend = 4;

  auto mode = base::StringToUInt32(modeStr.ToStdString()).value_or(-1);

  switch (mode) {
    case kOff:
      return "OFF";
    case kDoze:
      return "DOZE";
    case kOn:
      return "ON";
    case kDozeSuspend:
      return "DOZE_SUSPEND";
    case kOnSuspend:
      return "ON_SUSPEND";
  }
  return modeStr;
}

DisplayStateAnalyzer::DisplayStateAnalyzer(TraceProcessorContext* context)
    : context_(context),
      track_group_(
          TrackGroupTracker::GetOrCreate(context)->GetOrCreateTrackGroup(
              "Display")) {}

void DisplayStateAnalyzer::Analyze() {
  auto log_tbl = context_->storage->mutable_android_log_table();

  auto framework_state_track = track_group_.CreateStateTrack("State - Framework");

  for (const auto& entry :
       LogRange(context_, {log_tbl->tag().eq("DisplayDeviceRepository")})) {
    std::regex regex(R"(Display device changed state: ".*", ([\w]+))");
    std::smatch pieces_match;
    if (std::regex_match(entry.msg, pieces_match, regex)) {
      framework_state_track.setState(entry.timestamp,
                                     base::StringView{pieces_match[1]});
    }
  }

  auto sf_state_track = track_group_.CreateStateTrack("State - SurfaceFlinger");

  for (const auto& entry :
       LogRange(context_, {log_tbl->tag().eq("SurfaceFlinger")})) {
    std::regex regex(R"(Setting power mode ([\d]+) on display ([\d]+))");
    std::smatch pieces_match;
    if (std::regex_match(entry.msg, pieces_match, regex)) {
      sf_state_track.setState(
          entry.timestamp,
          PowerModeToString(base::StringView{pieces_match[1]}));
    }
  }

  auto hw_state_track = track_group_.CreateStateTrack("State - HAL");
  auto hw_brightness_counter =
      track_group_.CreateCounterTrack("Brightness - HAL");

  for (const auto& entry : LogRange(context_, {log_tbl->tag().eq("display")})) {
    std::regex stateRegex(
        R"(setPowerMode:: FBIOBLANK mode\(([\d]+)\), blank\(([\d]+)\))");
    std::smatch pieces_match;
    if (std::regex_match(entry.msg, pieces_match, stateRegex)) {
      hw_state_track.setState(
          entry.timestamp,
          PowerModeToString(base::StringView{pieces_match[1]}));
    }
    std::regex brightnessRegex(
        R"(level=([\d]+), DimmingOn=([\d]+), Hbm=([\d]+), LhbmOn=([\d]+)\.?)");
    if (std::regex_match(entry.msg, pieces_match, brightnessRegex)) {
      auto brightness = base::StringToDouble(pieces_match[1]);
      hw_brightness_counter.setValue(entry.timestamp, brightness.value());
    }
  }

  auto fw_brightness_counter =
      track_group_.CreateCounterTrack("Brightness - Framework");
  auto brightness_change_events_track =
      track_group_.CreateStateTrack("Brightness Change Events");
  for (const auto& entry :
       LogRange(context_, {log_tbl->tag().eq("DisplayPowerController[0]")})) {
    std::regex brightnessEventRegex(
        R"(BrightnessEvent: disp=([\d]+), brt=([\d.]+|NaN)(\(user_set\))?, rcmdBrt=([\d.]+|NaN), preBrt=([\d.]+|NaN), lux=([\d.]+|NaN), preLux=([\d.]+|NaN), hbmMax=([\d.]+|NaN), hbmMode=([\w]+), thrmMax=([\d.]+|NaN), flags=([\w_ ]*), reason=(.*))");
    std::smatch pieces_match;
    if (std::regex_match(entry.msg, pieces_match, brightnessEventRegex)) {
      auto brightness = base::StringToDouble(pieces_match[2]);

      auto args_inserter = [this, &pieces_match](
                               ArgsTracker::BoundInserter* inserter) {
        auto flags_key_id = context_->storage->InternString("flags");
        auto flags_val_id =
            context_->storage->InternString(base::StringView{pieces_match[11]});
        inserter->AddArg(flags_key_id, Variadic::String(flags_val_id));

        auto reason_key_id = context_->storage->InternString("reason");
        auto reason_val_id =
            context_->storage->InternString(base::StringView{pieces_match[12]});
        inserter->AddArg(reason_key_id, Variadic::String(reason_val_id));
      };

      fw_brightness_counter.setValue(entry.timestamp, brightness.value());
      brightness_change_events_track.createEvent(entry.timestamp,
                                                 "Brightness Changed", args_inserter);
    }
  }

  auto screen_blocked_track = track_group_.CreateStateTrack("Screen Blockers");

  for (const auto& entry :
       LogRange(context_, {log_tbl->tag().eq("DisplayPowerController[0]")})) {
    if (base::Contains(entry.msg, "Blocking screen on")) {
      screen_blocked_track.setState(entry.timestamp, "Screen On Blocked");
    } else if (base::Contains(entry.msg, "Blocking screen off")) {
      screen_blocked_track.setState(entry.timestamp, "Screen Off Blocked");
    } else if (base::Contains(entry.msg, "Unblocked screen")) {
      screen_blocked_track.clearState(entry.timestamp);
    }
  }
}

}  // namespace trace_processor
}  // namespace perfetto
