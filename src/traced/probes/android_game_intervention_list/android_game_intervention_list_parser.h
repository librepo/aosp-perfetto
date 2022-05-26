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

#ifndef SRC_TRACED_PROBES_ANDROID_GAME_INTERVENTION_LIST_ANDROID_GAME_INTERVENTION_LIST_PARSER_H_
#define SRC_TRACED_PROBES_ANDROID_GAME_INTERVENTION_LIST_ANDROID_GAME_INTERVENTION_LIST_PARSER_H_

#define MAX_AVAILABLE_MODE_COUNT 2

#include <cinttypes>
#include <string>

namespace perfetto {

struct GameModeInfo {
  uint32_t mode = 0;
  bool use_angle = false;
  double resolution_downscale = 1.0;
  double fps = 0.0;
};

struct AndroidGameIntervention {
  std::string name;
  uint64_t uid = 0;
  uint32_t current_mode = 0;
  uint32_t available_mode_count = 0;
  struct GameModeInfo game_mode_info[MAX_AVAILABLE_MODE_COUNT];
};

bool ReadAndroidGameInterventionListLine(
    char* line,
    AndroidGameIntervention* game_mode_intervention);
}  // namespace perfetto

#endif  // SRC_TRACED_PROBES_ANDROID_GAME_INTERVENTION_LIST_ANDROID_GAME_INTERVENTION_LIST_PARSER_H_
