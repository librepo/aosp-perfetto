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

#include "src/traced/probes/game_mode_intervention_list/game_mode_intervention_list_data_source.h"

#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_splitter.h"

#include "perfetto/ext/tracing/core/trace_writer.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

#include "src/traced/probes/game_mode_intervention_list/game_mode_intervention_list_parser.h"

using perfetto::protos::pbzero::GameModeInterventionListConfig;

namespace perfetto {

// making the descriptor static
const ProbesDataSource::Descriptor
    GameModeInterventionListDataSource::descriptor = {
        /* name */ "android.game_mode_intervention_list",
        /* flags */ Descriptor::kFlagsNone,
        /* fill_descriptor_func */ nullptr,
};

bool ParseGameModeInterventionListStream(
    protos::pbzero::GameModeInterventionList*
        game_mode_intervention_list_packet,
    const base::ScopedFstream& fs,
    const std::set<std::string>& package_name_filter) {
  bool is_parsed_fully = true;
  char line_buf[2048];
  while (fgets(line_buf, sizeof(line_buf), *fs) != nullptr) {
    GameModeIntervention game_mode_intervention_struct;
    if (!ReadGameModeInterventionListLine(line_buf,
                                          &game_mode_intervention_struct)) {
      is_parsed_fully = false;
      continue;
    }
    if (!package_name_filter.empty() &&
        package_name_filter.count(game_mode_intervention_struct.name) == 0) {
      continue;
    }
    auto* package = game_mode_intervention_list_packet->add_game_packages();
    package->set_name(game_mode_intervention_struct.name.c_str(),
                      game_mode_intervention_struct.name.size());
    package->set_uid(game_mode_intervention_struct.uid);
    package->set_current_mode(game_mode_intervention_struct.current_mode);
    for (int i = 0; i < 2; ++i) {
      if (game_mode_intervention_struct.game_mode_info[i].mode == 0) {
        break;
      }
      auto* game_mode_info = package->add_game_mode_info();
      game_mode_info->set_mode(
          game_mode_intervention_struct.game_mode_info[i].mode);
      game_mode_info->set_use_angle(
          game_mode_intervention_struct.game_mode_info[i].use_angle);
      game_mode_info->set_resolution_downscale(
          game_mode_intervention_struct.game_mode_info[i].resolution_downscale);
      game_mode_info->set_fps(
          game_mode_intervention_struct.game_mode_info[i].fps);
    }
  }
  return is_parsed_fully;
}

GameModeInterventionListDataSource::GameModeInterventionListDataSource(
    const DataSourceConfig& ds_config,
    TracingSessionID session_id,
    std::unique_ptr<TraceWriter> trace_writer)
    : ProbesDataSource(session_id, &descriptor),
      trace_writer_(std::move(trace_writer)) {
  GameModeInterventionListConfig::Decoder cfg(
      ds_config.game_mode_intervention_list_config_raw());
  for (auto name = cfg.package_name_filter(); name; ++name) {
    package_name_filter_.emplace((*name).ToStdString());
  }
}

void GameModeInterventionListDataSource::Start() {
  base::ScopedFstream fs(
      fopen("/data/system/game_mode_intervention.list", "r"));
  auto trace_packet = trace_writer_->NewTracePacket();
  auto* game_mode_intervention_list_packet =
      trace_packet->set_game_mode_intervention_list();
  if (!fs) {
    PERFETTO_ELOG("Failed to open game_mode_intervention.list");
    game_mode_intervention_list_packet->set_read_error(true);
    trace_packet->Finalize();
    trace_writer_->Flush();
    return;
  }

  bool is_parsed_fully = ParseGameModeInterventionListStream(
      game_mode_intervention_list_packet, fs, package_name_filter_);
  if (!is_parsed_fully) {
    game_mode_intervention_list_packet->set_parse_error(true);
  }
  if (ferror(*fs)) {
    game_mode_intervention_list_packet->set_read_error(true);
  }

  trace_packet->Finalize();
  trace_writer_->Flush();
}

void GameModeInterventionListDataSource::Flush(FlushRequestID,
                                               std::function<void()> callback) {
  callback();
}

GameModeInterventionListDataSource::~GameModeInterventionListDataSource() =
    default;

}  // namespace perfetto
