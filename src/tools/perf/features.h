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

#ifndef SRC_TOOLS_PERF_FEATURES_H_
#define SRC_TOOLS_PERF_FEATURES_H_

#include "perfetto/base/status.h"

#include "protos/perfetto/perf/perf.pb.h"

namespace perfetto {
namespace tools {
namespace perf {

class PerfFileReader;

class Features {
 public:
  base::Status Parse(PerfFileReader& reader);
  void FillProto(protos::Features& features) const;

  const protos::Features& features() const { return features_; }

 private:
  base::Status ParseSection(protos::FeatureId id, PerfFileReader& reader);
  protos::Features features_;
};

}  // namespace perf
}  // namespace tools
}  // namespace perfetto

#endif  // SRC_TOOLS_PERF_FEATURES_H_
