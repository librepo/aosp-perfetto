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

#include <cstdlib>
#include "perfetto/base/logging.h"
#include "src/traced/probes/game_mode_intervention_list/game_mode_intervention_list_data_source.h"

#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_splitter.h"

#include "perfetto/ext/tracing/core/trace_writer.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

#include "src/traced/probes/game_mode_intervention_list/game_mode_intervention_list_parser.h"

namespace perfetto {

bool ReadGameModeInterventionListLine(
    char* line,
    GameModeIntervention* game_mode_intervention) {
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
        long long uid = strtoll(string_splitter.cur_token(), &end, 10);
        if ((*end != '\0' && *end != '\n') ||
            *string_splitter.cur_token() == '\0') {
          PERFETTO_ELOG("Failed to parse game_mode_intervention.list uid.");
          return false;
        }
        game_mode_intervention->uid = static_cast<uint64_t>(uid);
        break;
      }
      case 2: {
        char* end;
        long long cur_mode = strtoll(string_splitter.cur_token(), &end, 10);
        if ((*end != '\0' && *end != '\n') ||
            *string_splitter.cur_token() == '\0') {
          PERFETTO_ELOG(
              "Failed to parse game_mode_intervention.list cur_mode.");
          return false;
        }
        game_mode_intervention->current_mode = static_cast<uint32_t>(cur_mode);
        break;
      }
      case 3: {
        char* end;
        long long game_mode = strtoll(string_splitter.cur_token(), &end, 10);
        if ((*end != '\0' && *end != '\n') ||
            *string_splitter.cur_token() == '\0') {
          PERFETTO_ELOG(
              "Failed to parse game_mode_intervention.list game_mode.");
          return false;
        }
        game_mode_intervention->game_mode_info[0].mode =
            static_cast<uint32_t>(game_mode);
        break;
      }
        // case 4: {
        //   char* interventions = string_splitter.cur_token();
        //   for (base::StringSplitter intervention_splitter(interventions,
        //   ','); intervention_splitter.Next();) {
        //     base::StringSplitter
        //     value_splitter(intervention_splitter.cur_token(), '='); char* key
        //     = value_splitter.cur_token(); char* end; if (strcmp(key, "angle")
        //     == 0) {
        //       value_splitter.Next();
        //       long long use_angle = strtoll(value_splitter.cur_token() ,
        //       &end, 10); if ((*end != '\0' && *end != '\n') ||
        //       *value_splitter.cur_token() == '\0') {
        //         PERFETTO_ELOG("Failed to parse game_mode_intervention.list
        //         use_angle."); return false;
        //       }
        //       game_mode_intervention->game_mode_info[0].use_angle = use_angle
        //       != 0;
        //     } else if (strcmp(key, "scaling") == 0) {
        //       value_splitter.Next();
        //       float resolution_downscale = strtof(value_splitter.cur_token(),
        //       &end); if ((*end != '\0' && *end != '\n') ||
        //       *value_splitter.cur_token() == '\0') {
        //         PERFETTO_ELOG("Failed to parse game_mode_intervention.list
        //         resolution_downscale."); return false;
        //       }
        //       game_mode_intervention->game_mode_info[0].resolution_downscale
        //       = resolution_downscale;
        //     } else if (strcmp(key, "fps") == 0) {
        //       value_splitter.Next();
        //       float fps = strtof(value_splitter.cur_token(), &end);
        //       if ((*end != '\0' && *end != '\n') ||
        //       *value_splitter.cur_token() == '\0') {
        //         PERFETTO_ELOG("Failed to parse game_mode_intervention.list
        //         fps."); return false;
        //       }
        //       game_mode_intervention->game_mode_info[0].fps = fps;
        //     }
        //   }
        //   break;
        // }
        // case 5: {
        //   char* end;
        //   long long game_mode = strtoll(string_splitter.cur_token(), &end,
        //   10); if ((*end != '\0' && *end != '\n') ||
        //   *string_splitter.cur_token() == '\0') {
        //     PERFETTO_ELOG("Failed to parse game_mode_intervention.list
        //     game_mode."); return false;
        //   }
        //   game_mode_intervention->game_mode_info[1].mode =
        //   static_cast<uint32_t>(game_mode); break;
        // }
        // case 6: {
        //   char* interventions = string_splitter.cur_token();
        //   for (base::StringSplitter intervention_splitter(interventions,
        //   ','); intervention_splitter.Next();) {
        //     base::StringSplitter
        //     value_splitter(intervention_splitter.cur_token(), '='); char* key
        //     = value_splitter.cur_token(); char* end; if (strcmp(key, "angle")
        //     == 0) {
        //       value_splitter.Next();
        //       long long use_angle = strtoll(value_splitter.cur_token() ,
        //       &end, 10); if ((*end != '\0' && *end != '\n') ||
        //       *value_splitter.cur_token() == '\0') {
        //         PERFETTO_ELOG("Failed to parse game_mode_intervention.list
        //         use_angle."); return false;
        //       }
        //       game_mode_intervention->game_mode_info[1].use_angle = use_angle
        //       != 0;
        //     } else if (strcmp(key, "scaling") == 0) {
        //       value_splitter.Next();
        //       float resolution_downscale = strtof(value_splitter.cur_token(),
        //       &end); if ((*end != '\0' && *end != '\n') ||
        //       *value_splitter.cur_token() == '\0') {
        //         PERFETTO_ELOG("Failed to parse game_mode_intervention.list
        //         resolution_downscale."); return false;
        //       }
        //       game_mode_intervention->game_mode_info[1].resolution_downscale
        //       = resolution_downscale;
        //     } else if (strcmp(key, "fps") == 0) {
        //       value_splitter.Next();
        //       float fps = strtof(value_splitter.cur_token(), &end);
        //       if ((*end != '\0' && *end != '\n') ||
        //       *value_splitter.cur_token() == '\0') {
        //         PERFETTO_ELOG("Failed to parse game_mode_intervention.list
        //         fps."); return false;
        //       }
        //       game_mode_intervention->game_mode_info[1].fps = fps;
        //     }
        //   }
        //   break;
        // }
    }
    ++idx;
  }
  return true;
}

}  // namespace perfetto
