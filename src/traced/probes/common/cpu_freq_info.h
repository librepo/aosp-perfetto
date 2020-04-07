/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef SRC_TRACED_PROBES_COMMON_CPU_FREQ_INFO_H_
#define SRC_TRACED_PROBES_COMMON_CPU_FREQ_INFO_H_

#include <string>
#include <vector>

#include "perfetto/ext/base/scoped_file.h"

namespace perfetto {

class CpuFreqInfo {
 public:
  virtual ~CpuFreqInfo();

  uint32_t GetCpuCount();

  // Virtual for testing.
  virtual void Initialize();
  virtual std::vector<uint32_t> GetFreqs(uint32_t cpu);
  virtual uint32_t GetCpuFreqIndex(uint32_t cpu, uint32_t freq);

  virtual base::ScopedDir OpenCpuDir();
  virtual std::string ReadFile(std::string path);

 private:
  std::vector<std::vector<uint32_t>> frequencies_;
};

}  // namespace perfetto

#endif  // SRC_TRACED_PROBES_COMMON_CPU_FREQ_INFO_H_
