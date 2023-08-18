/*
 * Copyright (C) 2023 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_BASE_CLIENT_IDENTITIES_H_
#define INCLUDE_PERFETTO_EXT_BASE_CLIENT_IDENTITIES_H_

#include "perfetto/ext/base/sys_types.h"

#include <cstdint>

namespace perfetto {
namespace base {

using MachineID = uint32_t;
constexpr MachineID kDefaultMachineID = 0;

class ClientIdentities {
 public:
  ClientIdentities() = default;
  ClientIdentities(uid_t uid, pid_t pid, MachineID machine_id)
      : uid_(uid), pid_(pid), machine_id_(machine_id) {}

  bool operator==(const ClientIdentities& other) const {
    return uid() == other.uid() && pid() == other.pid() &&
           machine_id() == other.machine_id();
  }
  bool operator!=(const ClientIdentities& other) const {
    return !(*this == other);
  }

  bool has_uid() const { return uid_ != kInvalidUid; }
  uid_t uid() const { return uid_; }
  bool has_pid() const { return pid_ != kInvalidPid; }
  pid_t pid() const { return pid_; }
  bool has_machine_id() const { return machine_id_ != kDefaultMachineID; }
  MachineID machine_id() const { return machine_id_; }

 private:
  uid_t uid_ = kInvalidUid;
  pid_t pid_ = kInvalidPid;
  MachineID machine_id_ = kDefaultMachineID;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_CLIENT_IDENTITIES_H_
