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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_ANDROID_BUGREPORT_ANDROID_BATTERY_STATS_HISTORY_STRING_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_ANDROID_BUGREPORT_ANDROID_BATTERY_STATS_HISTORY_STRING_TRACKER_H_

#include <bitset>
#include <cstdint>
#include <optional>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/public/compiler.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/metadata_tables_py.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto::trace_processor {

class AndroidBatteryStatsHistoryStringTracker : public Destructible {
 public:
  ~AndroidBatteryStatsHistoryStringTracker() override;

  static AndroidBatteryStatsHistoryStringTracker* GetOrCreate(
      TraceProcessorContext* context) {
    if (!context->android_battery_stats_history_tracker) {
      context->android_battery_stats_history_tracker.reset(
          new AndroidBatteryStatsHistoryStringTracker());
    }
    return static_cast<AndroidBatteryStatsHistoryStringTracker*>(
        context->android_battery_stats_history_tracker.get());
  }

  int32_t GetUid(uint64_t index) { return hsp_items_[index].uid; }

  const std::string& GetString(uint64_t index) { return hsp_items_[index].str; }

  // Associate the given uid and string with the given index.
  base::Status SetStringPoolItem(uint64_t index,
                                 int32_t uid,
                                 const std::string& str);

 private:
  struct HistoryStringPoolItem {
    // max uid is 2^31 - 2. Battery stats sometimes gives us uid of -1, so make
    // this signed.
    int32_t uid;
    std::string str;
  };

  std::vector<HistoryStringPoolItem> hsp_items_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_ANDROID_BUGREPORT_ANDROID_BATTERY_STATS_HISTORY_STRING_TRACKER_H_
