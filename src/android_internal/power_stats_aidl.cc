/*
 * Copyright (C) 2021 The Android Open Source Project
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

#include "src/android_internal/power_stats_aidl.h"

#include "perfetto/ext/base/utils.h"

#include <vector>

#include <aidl/android/hardware/power/stats/IPowerStats.h>
#include <android/binder_manager.h>

namespace perfetto {
namespace android_internal {

using aidl::android::hardware::power::stats::EnergyConsumerResult;
using aidl::android::hardware::power::stats::IPowerStats;

namespace {

std::shared_ptr<IPowerStats> g_svc;

IPowerStats* MaybeGetService() {
  if (!g_svc) {
    static const char kInstance[] =
        "android.hardware.power.stats.IPowerStats/default";
    if (!AServiceManager_isDeclared(kInstance)) {
      return nullptr;
    }
    ndk::SpAIBinder binder(AServiceManager_getService(kInstance));
    g_svc = IPowerStats::fromBinder(binder);
  }
  return g_svc.get();
}

void ResetService() {
  g_svc.reset();
}

}  // namespace

bool GetEnergyConsumed(EnergyEstimationBreakdown* breakdown,
                       size_t* size_of_arr) {
  const size_t in_array_size = *size_of_arr;
  *size_of_arr = 0;
  IPowerStats* svc = MaybeGetService();
  if (svc == nullptr) {
    return false;
  }

  std::vector<int> ids;
  std::vector<EnergyConsumerResult> result;
  ndk::ScopedAStatus status = svc->getEnergyConsumed(ids, &result);

  if (!status.isOk()) {
    if (status.getStatus() == STATUS_DEAD_OBJECT) {
      // Service has died.  Reset it to attempt to acquire a new one next time.
      ResetService();
    }
    return false;
  }
  *size_of_arr = std::min(in_array_size, result.size());
  for (size_t i = 0; i < *size_of_arr; ++i) {
    const auto& r = result[i];
    breakdown[i].energy_consumer_id = r.id;
    breakdown[i].uid = UNSPECIFIED_PROCESS_UID;
    breakdown[i].energy_uws = r.energyUWs;

    for (const auto& attribution : r.attribution) {
      ++i;
      if (i >= *size_of_arr) {
        break;
      }
      breakdown[i].energy_consumer_id = r.id;
      breakdown[i].uid = attribution.uid;
      breakdown[i].energy_uws = attribution.energyUWs;
    }
  }

  return true;
}

}  // namespace android_internal
}  // namespace perfetto
