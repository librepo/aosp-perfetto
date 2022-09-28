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

#include "statsd_cmd.h"

#include <binder/IResultReceiver.h>
#include <binder/IServiceManager.h>
#include <binder/IShellCallback.h>
#include <utils/Vector.h>

namespace perfetto {
namespace android_internal {

constexpr char kStatsService[] = "stats";

bool RunStatsdShellCmd(int in,
                       int out,
                       int err,
                       const char** argv,
                       uint32_t argc) {
  const android::sp<android::IServiceManager> manager =
      android::defaultServiceManager();

  android::sp<android::IBinder> service =
      manager->getService(android::String16(kStatsService));
  if (!service) {
    return false;
  }
  android::Vector<android::String16> args;
  for (uint32_t i = 0; i < argc; ++i) {
    args.push_back(android::String16(argv[i]));
  }
  android::status_t error = android::IBinder::shellCommand(
      service, in, out, err, args, nullptr, nullptr);
  return error == android::OK;
}

}  // namespace android_internal
}  // namespace perfetto
