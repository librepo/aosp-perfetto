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

#include <optional>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_utils.h"
#include "protos/perfetto/trace/ftrace/thermal.pbzero.h"
#include "protos/perfetto/trace/ftrace/thermal_exynos.pbzero.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/importers/ftrace/thermal_tracker.h"

namespace perfetto {
namespace trace_processor {

namespace {

constexpr std::array<std::string_view, 7> kAcpmThermalZones = {
    "BIG", "MID", "LITTLE", "GPU", "ISP", "TPU", "AUR"};

std::optional<std::string_view> convertAcpmTzIdToName(size_t tz_id) {
  if (tz_id >= kAcpmThermalZones.size()) {
    PERFETTO_ELOG("Unknown acpm thermal zone id %lu", tz_id);
    return std::nullopt;
  }
  return kAcpmThermalZones[tz_id];
}

}  // namespace

ThermalTracker::ThermalTracker(TraceProcessorContext* context)
    : context_(context) {}

void ThermalTracker::ParseThermalTemperature(int64_t timestamp,
                                             protozero::ConstBytes blob) {
  protos::pbzero::ThermalTemperatureFtraceEvent::Decoder event(blob.data,
                                                               blob.size);
  auto thermal_zone = event.thermal_zone().ToStdString();
  auto temp = static_cast<double>(event.temp());
  PushTemperatureCounter(timestamp, thermal_zone, temp);
}

void ThermalTracker::ParseCdevUpdate(int64_t timestamp,
                                     protozero::ConstBytes blob) {
  protos::pbzero::CdevUpdateFtraceEvent::Decoder event(blob.data, blob.size);
  auto cdev = event.type().ToStdString();
  auto target = static_cast<double>(event.target());
  PushCdevTargetCounter(timestamp, cdev, target);
}

void ThermalTracker::ParseThermalExynosAcpmBulk(protozero::ConstBytes blob) {
  protos::pbzero::ThermalExynosAcpmBulkFtraceEvent::Decoder event(blob.data,
                                                                  blob.size);
  auto tz_id = static_cast<size_t>(event.tz_id());
  std::optional<std::string_view> thermal_zone = convertAcpmTzIdToName(tz_id);
  if (!thermal_zone.has_value()) return;
  auto timestamp = static_cast<int64_t>(event.timestamp());
  // Record acpm tz temperature
  auto temp = static_cast<double>(event.current_temp());
  PushTemperatureCounter(timestamp, thermal_zone.value(), temp);
  // Record cdev target of tz's cooling device.
  auto target = static_cast<double>(event.cdev_state());
  PushCdevTargetCounter(timestamp, thermal_zone.value(), target);
}

void ThermalTracker::ParseThermalExynosAcpmHighOverhead(
    int64_t timestamp, protozero::ConstBytes blob) {
  protos::pbzero::ThermalExynosAcpmHighOverheadFtraceEvent::Decoder event(
      blob.data, blob.size);
  auto tz_id = static_cast<size_t>(event.tz_id());
  std::optional<std::string_view> thermal_zone = convertAcpmTzIdToName(tz_id);
  if (!thermal_zone.has_value()) return;
  // Record acpm tz temperature
  auto temp = static_cast<double>(event.current_temp());
  PushTemperatureCounter(timestamp, thermal_zone.value(), temp);
  // Record cdev target of tz's cooling device.
  auto target = static_cast<double>(event.cdev_state());
  PushCdevTargetCounter(timestamp, thermal_zone.value(), target);
}

void ThermalTracker::PushTemperatureCounter(int64_t timestamp,
                                            std::string_view thermal_zone,
                                            double temp) {
  base::StackString<255> counter_name("%.*s Temperature",
                                      static_cast<int>(thermal_zone.size()),
                                      thermal_zone.data());
  PushCounter(timestamp, counter_name.string_view(), temp);
}

void ThermalTracker::PushCdevTargetCounter(int64_t timestamp,
                                           std::string_view cdev,
                                           double target) {
  base::StackString<255> counter_name(
      "%.*s Cooling Device", static_cast<int>(cdev.size()), cdev.data());
  PushCounter(timestamp, counter_name.string_view(), target);
}

void ThermalTracker::PushCounter(int64_t timestamp,
                                 base::StringView counter_name, double value) {
  StringId name = context_->storage->InternString(counter_name);
  TrackId track = context_->track_tracker->InternGlobalCounterTrack(
      TrackTracker::Group::kThermals, name);
  context_->event_tracker->PushCounter(timestamp, value, track);
}

}  // namespace trace_processor
}  // namespace perfetto
