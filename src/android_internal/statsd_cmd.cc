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

#include <aidl/android/os/IStatsd.h>
#include <android-base/logging.h>
#include <android/binder_manager.h>
#include <binder/IResultReceiver.h>
#include <binder/IServiceManager.h>
#include <binder/IShellCallback.h>
#include <utils/Vector.h>

using aidl::android::os::IStatsd;

namespace perfetto {
namespace android_internal {

bool StatsdAddDataSubscriber(int in, int out, int timeoutSeconds) {
  const android::sp<android::IServiceManager> manager =
      android::defaultServiceManager();

  ::ndk::SpAIBinder service(AServiceManager_getService("stats"));
  std::shared_ptr<IStatsd> statsd = IStatsd::fromBinder(service);
  if (statsd == nullptr) {
    PLOG(ERROR) << "statsd was nullptr";
    return false;
  }
  ::ndk::ScopedFileDescriptor inFd(in);
  ::ndk::ScopedFileDescriptor outFd(out);
  ::ndk::ScopedAStatus error =
      statsd->addDataSubscriber(inFd, outFd, timeoutSeconds);
  if (!error.isOk()) {
    PLOG(ERROR) << error.getDescription();
    return false;
  }
  return true;
}

}  // namespace android_internal
}  // namespace perfetto
