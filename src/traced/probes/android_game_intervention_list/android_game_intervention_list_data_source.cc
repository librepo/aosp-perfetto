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

#include "src/traced/probes/android_game_intervention_list/android_game_intervention_list_data_source.h"

#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_splitter.h"

#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/tracing/core/trace_writer.h"
#include "perfetto/tracing/core/data_source_config.h"
#include "protos/perfetto/config/android/android_game_intervention_list_config.pbzero.h"
#include "protos/perfetto/trace/android/android_game_intervention_list.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

#include "src/traced/probes/android_game_intervention_list/android_game_intervention_list_parser.h"

namespace perfetto {

// making the descriptor static
const ProbesDataSource::Descriptor
    AndroidGameInterventionListDataSource::descriptor = {
        /* name */ "android.game_interventions",
        /* flags */ Descriptor::kFlagsNone,
        /* fill_descriptor_func */ nullptr,
};

bool AndroidGameInterventionListDataSource::
    ParseAndroidGameInterventionListStream(
        protos::pbzero::AndroidGameInterventionList*
            android_game_intervention_list_packet,
        const base::ScopedFstream& fs,
        const std::vector<std::string>& package_name_filter) {
  bool is_parsed_fully = true;
  char line_buf[2048];
  while (fgets(line_buf, sizeof(line_buf), *fs) != nullptr) {
    AndroidGameIntervention game_mode_intervention_struct;
    if (!ReadAndroidGameInterventionListLine(line_buf,
                                             &game_mode_intervention_struct)) {
      is_parsed_fully = false;
      continue;
    }
    if (!package_name_filter.empty() &&
        std::count(package_name_filter.begin(), package_name_filter.end(),
                   game_mode_intervention_struct.name) == 0) {
      continue;
    }
    auto* package = android_game_intervention_list_packet->add_game_packages();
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
          static_cast<float>(game_mode_intervention_struct.game_mode_info[i]
                                 .resolution_downscale));
      game_mode_info->set_fps(static_cast<float>(
          game_mode_intervention_struct.game_mode_info[i].fps));
    }
  }
  return is_parsed_fully;
}

AndroidGameInterventionListDataSource::AndroidGameInterventionListDataSource(
    const DataSourceConfig& ds_config,
    TracingSessionID session_id,
    std::unique_ptr<TraceWriter> trace_writer)
    : ProbesDataSource(session_id, &descriptor),
      trace_writer_(std::move(trace_writer)) {
  perfetto::protos::pbzero::AndroidGameInterventionListConfig::Decoder cfg(
      ds_config.android_game_intervention_list_config_raw());
  for (auto name = cfg.package_name_filter(); name; ++name) {
    package_name_filter_.emplace_back((*name).ToStdString());
  }
}

void AndroidGameInterventionListDataSource::Start() {
  static const char kAndroidGameInterventionListFileName[] =
      "/data/system/game_mode_intervention.list";

  base::ScopedFstream fs(fopen(kAndroidGameInterventionListFileName, "r"));
  auto trace_packet = trace_writer_->NewTracePacket();
  auto* android_game_intervention_list_packet =
      trace_packet->set_android_game_intervention_list();
  if (!fs) {
    PERFETTO_ELOG("Failed to open %s", kAndroidGameInterventionListFileName);
    android_game_intervention_list_packet->set_read_error(true);
  } else {
    bool is_parsed_fully = ParseAndroidGameInterventionListStream(
        android_game_intervention_list_packet, fs, package_name_filter_);
    if (!is_parsed_fully) {
      android_game_intervention_list_packet->set_parse_error(true);
    }
    if (ferror(*fs)) {
      android_game_intervention_list_packet->set_read_error(true);
    }
  }

  trace_packet->Finalize();
  trace_writer_->Flush();
}

void AndroidGameInterventionListDataSource::Flush(
    FlushRequestID,
    std::function<void()> callback) {
  callback();
}

AndroidGameInterventionListDataSource::
    ~AndroidGameInterventionListDataSource() = default;

bool ReadAndroidGameInterventionListLine(
    char* line,
    AndroidGameIntervention* game_mode_intervention) {
  size_t idx = 0;
  for (base::StringSplitter string_splitter(line, ' ');
       string_splitter.Next();) {
    switch (idx) {
      case 0:
        game_mode_intervention->name = std::string(
            string_splitter.cur_token(), string_splitter.cur_token_size());
        break;
      case 1: {
        char* end;
        int64_t uid = strtoll(string_splitter.cur_token(), &end, 10);
        if ((*end != '\0' && *end != '\n') ||
            *string_splitter.cur_token() == '\0') {
          PERFETTO_DLOG("Failed to parse game_mode_intervention.list uid.");
          return false;
        }
        game_mode_intervention->uid = static_cast<uint64_t>(uid);
        break;
      }
      case 2: {
        char* end;
        int64_t cur_mode = strtoll(string_splitter.cur_token(), &end, 10);
        if ((*end != '\0' && *end != '\n') ||
            *string_splitter.cur_token() == '\0') {
          PERFETTO_DLOG(
              "Failed to parse game_mode_intervention.list cur_mode.");
          return false;
        }
        game_mode_intervention->current_mode = static_cast<uint32_t>(cur_mode);
        break;
      }
      case 3: {
        char* end;
        int64_t game_mode = strtoll(string_splitter.cur_token(), &end, 10);
        if ((*end != '\0' && *end != '\n') ||
            *string_splitter.cur_token() == '\0') {
          PERFETTO_DLOG(
              "Failed to parse game_mode_intervention.list game_mode.");
          return false;
        }
        game_mode_intervention->game_mode_info[0].mode =
            static_cast<uint32_t>(game_mode);
        break;
      }
      case 4: {
        char* interventions = string_splitter.cur_token();
        for (base::StringSplitter intervention_splitter(interventions, ',');
             intervention_splitter.Next();) {
          base::StringSplitter value_splitter(intervention_splitter.cur_token(),
                                              '=');
          value_splitter.Next();
          char* key = value_splitter.cur_token();
          char* end;
          if (strcmp(key, "angle") == 0) {
            value_splitter.Next();
            int64_t use_angle = strtoll(value_splitter.cur_token(), &end, 10);
            if ((*end != '\0' && *end != '\n') ||
                *value_splitter.cur_token() == '\0') {
              PERFETTO_DLOG(
                  "Failed to parse game_mode_intervention.list use_angle.");
              return false;
            }
            game_mode_intervention->game_mode_info[0].use_angle =
                use_angle != 0;
          } else if (strcmp(key, "scaling") == 0) {
            value_splitter.Next();
            double resolution_downscale =
                strtod(value_splitter.cur_token(), &end);
            if ((*end != '\0' && *end != '\n') ||
                *value_splitter.cur_token() == '\0') {
              PERFETTO_DLOG(
                  "Failed to parse game_mode_intervention.list "
                  "resolution_downscale.");
              return false;
            }
            game_mode_intervention->game_mode_info[0].resolution_downscale =
                resolution_downscale;
          } else if (strcmp(key, "fps") == 0) {
            value_splitter.Next();
            double fps = strtod(value_splitter.cur_token(), &end);
            if ((*end != '\0' && *end != '\n') ||
                *value_splitter.cur_token() == '\0') {
              PERFETTO_DLOG("Failed to parse game_mode_intervention.list fps.");
              return false;
            }
            game_mode_intervention->game_mode_info[0].fps = fps;
          }
        }
        game_mode_intervention->available_mode_count = 1;
        break;
      }
      case 5: {
        char* end;
        int64_t game_mode = strtoll(string_splitter.cur_token(), &end, 10);
        if ((*end != '\0' && *end != '\n') ||
            *string_splitter.cur_token() == '\0') {
          PERFETTO_DLOG(
              "Failed to parse game_mode_intervention.list game_mode.");
          return false;
        }
        game_mode_intervention->game_mode_info[1].mode =
            static_cast<uint32_t>(game_mode);
        break;
      }
      case 6: {
        char* interventions = string_splitter.cur_token();
        for (base::StringSplitter intervention_splitter(interventions, ',');
             intervention_splitter.Next();) {
          base::StringSplitter value_splitter(intervention_splitter.cur_token(),
                                              '=');
          value_splitter.Next();
          char* key = value_splitter.cur_token();
          char* end;
          if (strcmp(key, "angle") == 0) {
            value_splitter.Next();
            int64_t use_angle = strtoll(value_splitter.cur_token(), &end, 10);
            if ((*end != '\0' && *end != '\n') ||
                *value_splitter.cur_token() == '\0') {
              PERFETTO_DLOG(
                  "Failed to parse game_mode_intervention.list use_angle.");
              return false;
            }
            game_mode_intervention->game_mode_info[1].use_angle =
                use_angle != 0;
          } else if (strcmp(key, "scaling") == 0) {
            value_splitter.Next();
            double resolution_downscale =
                strtod(value_splitter.cur_token(), &end);
            if ((*end != '\0' && *end != '\n') ||
                *value_splitter.cur_token() == '\0') {
              PERFETTO_DLOG(
                  "Failed to parse game_mode_intervention.list "
                  "resolution_downscale.");
              return false;
            }
            game_mode_intervention->game_mode_info[1].resolution_downscale =
                resolution_downscale;
          } else if (strcmp(key, "fps") == 0) {
            value_splitter.Next();
            double fps = strtod(value_splitter.cur_token(), &end);
            if ((*end != '\0' && *end != '\n') ||
                *value_splitter.cur_token() == '\0') {
              PERFETTO_DLOG("Failed to parse game_mode_intervention.list fps.");
              return false;
            }
            game_mode_intervention->game_mode_info[1].fps = fps;
          }
        }
        game_mode_intervention->available_mode_count += 1;
        break;
      }
    }
    ++idx;
  }
  return true;
}

}  // namespace perfetto
