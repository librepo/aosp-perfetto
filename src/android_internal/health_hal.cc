/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include "src/android_internal/health_hal.h"

#include <android/binder_manager.h>
#include <aidl/android/hardware/health/IHealth.h>
#include <android/hardware/health/2.0/IHealth.h>
#include <healthhalutils/HealthHalUtils.h>
#include <health-shim/shim.h>

namespace perfetto {
namespace android_internal {

using HidlHealth = ::android::hardware::health::V2_0::IHealth;
using ::aidl::android::hardware::health::HealthShim;
using ::aidl::android::hardware::health::IHealth;
using ::android::hardware::health::V2_0::get_health_service;
using ::std::string_literals::operator""s;

namespace {

std::shared_ptr<IHealth> g_svc;

void ResetService() {
  auto aidl_name = IHealth::descriptor + "/default"s;
  if (AServiceManager_isDeclared(aidl_name.c_str())) {
    ndk::SpAIBinder binder(AServiceManager_waitForService(aidl_name.c_str()));
    g_svc = IHealth::fromBinder(binder);
    if (g_svc != nullptr) {
      return;
    }
  }
  android::sp<HidlHealth> hidl_health = get_health_service();
  if (hidl_health != nullptr) {
    g_svc = ndk::SharedRefBase::make<HealthShim>(hidl_health);
  }
}

}  // namespace

bool GetBatteryCounter(BatteryCounter counter, int64_t* value) {
  *value = 0;
  if (!g_svc)
    ResetService();

  if (!g_svc)
    return false;

  // The Android VNDK documentation states that for blocking services, the
  // caller blocks until the reply is received and the callback is called inline
  // in the same thread.
  // See https://source.android.com/devices/architecture/hidl/threading .

  ndk::ScopedAStatus status;
  int32_t value32;

  switch (counter) {
    case BatteryCounter::kUnspecified:
      return false;

    case BatteryCounter::kCharge:
      status = g_svc->getChargeCounterUah(&value32);
      break;

    case BatteryCounter::kCapacityPercent:
      status = g_svc->getCapacity(&value32);
      break;

    case BatteryCounter::kCurrent:
      status = g_svc->getCurrentNowMicroamps(&value32);
      break;

    case BatteryCounter::kCurrentAvg:
      status = g_svc->getCurrentAverageMicroamps(&value32);
      break;
  }  // switch(counter)

  if (status.isOk()) {
    *value = value32;
    return true;
  }

  if (status.getStatus() == STATUS_DEAD_OBJECT) {
    g_svc.reset();
  }
  return false;
}

}  // namespace android_internal
}  // namespace perfetto
