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

#include <variant>

#include <android/binder_manager.h>
#include <aidl/android/hardware/health/IHealth.h>
#include <android/hardware/health/2.0/IHealth.h>
#include <healthhalutils/HealthHalUtils.h>

namespace perfetto {
namespace android_internal {

using HidlHealth = ::android::hardware::health::V2_0::IHealth;
using ::aidl::android::hardware::health::IHealth;
using ::android::hardware::Return;
using ::android::hardware::health::V2_0::Result;
using ::std::string_literals::operator""s;

namespace {

using HealthService = std::variant<
    std::monostate, android::sp<HidlHealth>, std::shared_ptr<IHealth>>;
HealthService g_svc = std::monostate{};

void ResetService() {
  auto aidl_name = IHealth::descriptor + "/default"s;
  if (AServiceManager_isDeclared(aidl_name.c_str())) {
    ndk::SpAIBinder binder(AServiceManager_waitForService(aidl_name.c_str()));
    auto aidl_service = IHealth::fromBinder(binder);
    if (aidl_service != nullptr) {
      g_svc = aidl_service;
      return;
    }
  }
  auto hidl_service = ::android::hardware::health::V2_0::get_health_service();
  if (hidl_service != nullptr) {
    g_svc = hidl_service;
  }
}

bool GetBatteryCounterHidl(BatteryCounter counter, int64_t* value) {
  // The Android HIDL documentation states that for blocking services, the
  // caller blocks until the reply is received and the callback is called inline
  // in the same thread.
  // See https://source.android.com/devices/architecture/hidl/threading .

  android::sp<HidlHealth> svc = std::get<android::sp<HidlHealth>>(g_svc);
  Return<void> ret;
  Result res = Result::UNKNOWN;
  switch (counter) {
    case BatteryCounter::kUnspecified:
      break;

    case BatteryCounter::kCharge:
      ret = svc->getChargeCounter(
          [&res, value](Result hal_res, int32_t hal_value) {
            res = hal_res;
            *value = hal_value;
          });
      break;

    case BatteryCounter::kCapacityPercent:
      ret = svc->getCapacity([&res, value](Result hal_res, int32_t hal_value) {
        res = hal_res;
        *value = hal_value;
      });
      break;

    case BatteryCounter::kCurrent:
      ret =
          svc->getCurrentNow([&res, value](Result hal_res, int32_t hal_value) {
            res = hal_res;
            *value = hal_value;
          });
      break;

    case BatteryCounter::kCurrentAvg:
      ret = svc->getCurrentAverage(
          [&res, value](Result hal_res, int32_t hal_value) {
            res = hal_res;
            *value = hal_value;
          });
      break;
  }  // switch(counter)

  if (ret.isDeadObject()) {
    svc.clear();
    g_svc = std::monostate{};
  }

  return ret.isOk() && res == Result::SUCCESS;
}

bool GetBatteryCounterAidl(BatteryCounter counter, int64_t* value) {
  std::shared_ptr<IHealth> svc = std::get<std::shared_ptr<IHealth>>(g_svc);
  ndk::ScopedAStatus status;
  int32_t value32;

  switch (counter) {
    case BatteryCounter::kUnspecified:
      return false;

    case BatteryCounter::kCharge:
      status = svc->getChargeCounterUah(&value32);
      break;

    case BatteryCounter::kCapacityPercent:
      status = svc->getCapacity(&value32);
      break;

    case BatteryCounter::kCurrent:
      status = svc->getCurrentNowMicroamps(&value32);
      break;

    case BatteryCounter::kCurrentAvg:
      status = svc->getCurrentAverageMicroamps(&value32);
      break;
  }  // switch(counter)

  if (status.isOk()) {
    *value = value32;
    return true;
  }

  if (status.getStatus() == STATUS_DEAD_OBJECT) {
    svc.reset();
    g_svc = std::monostate{};
  }

  return false;
}

}  // namespace

bool GetBatteryCounter(BatteryCounter counter, int64_t* value) {
  *value = 0;
  if (std::holds_alternative<std::monostate>(g_svc))
    ResetService();

  if (std::holds_alternative<std::monostate>(g_svc))
    return false;

  if (std::holds_alternative<std::shared_ptr<IHealth>>(g_svc)) {
    return GetBatteryCounterAidl(counter, value);
  }
  return GetBatteryCounterHidl(counter, value);
}

}  // namespace android_internal
}  // namespace perfetto
