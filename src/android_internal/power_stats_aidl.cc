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
using android::sp;

namespace {

std::shared_ptr<IPowerStats> g_svc;

bool GetService() {
  if (!g_svc) {
    // Service name is IPowerStats::descriptor + "/default".
    static const char kSvcSuffix[] = "/default";
    char svc_name[128];
    strncpy(svc_name, IPowerStats::descriptor,
            sizeof(svc_name) - sizeof(kSvcSuffix));
    svc_name[sizeof(svc_name) - sizeof(kSvcSuffix)] = '\0';
    strcat(svc_name, kSvcSuffix);

    if (!AServiceManager_isDeclared(svc_name)) {
      return false;
    }
    ndk::SpAIBinder binder(AServiceManager_waitForService(svc_name));
    g_svc = IPowerStats::fromBinder(binder);
  }
  return g_svc != nullptr;
}

}  // namespace

bool GetEnergyConsumed(EnergyEstimationBreakdown* breakdown,
                       size_t* size_of_arr) {
  const size_t in_array_size = *size_of_arr;
  *size_of_arr = 0;
  if (!GetService())
    return false;

  std::vector<int> ids;
  std::vector<EnergyConsumerResult> result;
  ndk::ScopedAStatus status = g_svc->getEnergyConsumed(ids, &result);

  if (!status.isOk()) {
    return false;
  }
  *size_of_arr = std::min(in_array_size, result.size());
  for (size_t i = 0; i < *size_of_arr; ++i) {
    const auto& r = result[i];
    breakdown[i].energy_consumer_id = r.id;
    breakdown[i].energy_uws = r.energyUWs;

    size_t j = 0;
    for (const auto& attribution : r.attribution) {
      if (j >= base::ArraySize(breakdown[i].uid_breakdown)) {
        break;
      }
      breakdown[i].uid_breakdown[j].uid = attribution.uid;
      breakdown[i].uid_breakdown[j].energy_uws = attribution.energyUWs;
      ++j;
    }
    breakdown[i].uid_breakdown_size = j;
  }

  return true;
}

}  // namespace android_internal
}  // namespace perfetto
