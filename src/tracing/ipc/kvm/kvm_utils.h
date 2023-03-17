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

#ifndef SRC_TRACING_IPC_KVM_KVM_UTILS_H_
#define SRC_TRACING_IPC_KVM_KVM_UTILS_H_

#include <string>
#include <unordered_map>

#include "perfetto/ext/base/status_or.h"

namespace perfetto {

class KvmDebugDir {
 public:
  ~KvmDebugDir() = default;

  base::StatusOr<int64_t> GetTscOffset(uint32_t context_id);

  bool has_tsc_offset_for_context(uint32_t context_id) const {
    return tsc_offsets_.find(context_id) != tsc_offsets_.end();
  }

  void Clear() { tsc_offsets_.clear(); }
  static KvmDebugDir& GetInstance();

 private:
  explicit KvmDebugDir(std::string kvm_debug_dir_path);
  KvmDebugDir(const KvmDebugDir& other) = delete;
  KvmDebugDir(KvmDebugDir&& other) = delete;

  // A map of context_id -> tsc-offset.
  std::unordered_map<uint32_t, int64_t> tsc_offsets_;
  std::string kvm_debug_dir_;
};

}  // namespace perfetto

#endif  // SRC_TRACING_IPC_KVM_KVM_UTILS_H_
