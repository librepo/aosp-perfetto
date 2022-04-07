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

#ifndef SRC_TRACED_PROBES_GAME_MODE_INTERVENTION_LIST_GAME_MODE_INTERVENTION_LIST_DATA_SOURCE_H_
#define SRC_TRACED_PROBES_GAME_MODE_INTERVENTION_LIST_GAME_MODE_INTERVENTION_LIST_DATA_SOURCE_H_

#include <functional>
#include <memory>
#include <vector>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/scoped_file.h"

#include "perfetto/ext/tracing/core/basic_types.h"
#include "perfetto/tracing/core/data_source_config.h"
#include "protos/perfetto/config/android/game_mode_intervention_list_config.pbzero.h"
#include "protos/perfetto/trace/android/game_mode_intervention_list.pbzero.h"

#include "src/traced/probes/probes_data_source.h"

namespace perfetto {

class TraceWriter;

class GameModeInterventionListDataSource : public ProbesDataSource {
 public:
  static const ProbesDataSource::Descriptor descriptor;

  GameModeInterventionListDataSource(const DataSourceConfig& ds_config,
                                     TracingSessionID sesssion_id,
                                     std::unique_ptr<TraceWriter> trace_writer);

  ~GameModeInterventionListDataSource() override;                               

  // ProvesDataSource implementaion.
  void Start() override;
  void Flush(FlushRequestID, std::function<void()> callback) override;

  //Exposed for testing
  static bool ParseGameModeInterventionListStream(
      protos::pbzero::GameModeInterventionList* game_mode_intervention_list,
      const base::ScopedFstream& fs,
      const std::vector<std::string>& package_name_filter);

 private:
  std::vector<std::string> package_name_filter_;
  std::unique_ptr<TraceWriter> trace_writer_;
};
}  // namespace perfetto

#endif  // SRC_TRACED_PROBES_GAME_MODE_INTERVENTION_LIST_GAME_MODE_INTERVENTION_LIST_DATA_SOURCE_H_
