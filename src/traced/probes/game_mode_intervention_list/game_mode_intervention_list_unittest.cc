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

#include <stdio.h>

#include <set>
#include <string>

#include "perfetto/ext/base/pipe.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace/android/game_mode_intervention_list.gen.h"
#include "protos/perfetto/trace/android/game_mode_intervention_list.pbzero.h"
#include "src/traced/probes/game_mode_intervention_list/game_mode_intervention_list_parser.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace {

TEST(GameModeInterventionListDataSourceTest, ParseLineAllModes) {
  char kLine[] =
      "com.test.app 1234 1 2 "
      "angle=0,scaling=1.0,fps=60 "
      "3 angle=1,scaling=0.4,fps=22.5\n";
  GameModeIntervention game_mode_intervention;
  ASSERT_TRUE(ReadGameModeInterventionListLine(kLine, &game_mode_intervention));
  EXPECT_EQ(game_mode_intervention.name, "com.test.app");
  EXPECT_EQ(game_mode_intervention.uid, 1234ul);
  EXPECT_EQ(game_mode_intervention.current_mode, 1u);
  EXPECT_EQ(game_mode_intervention.game_mode_info[0].mode, 2u);
  EXPECT_EQ(game_mode_intervention.game_mode_info[0].use_angle, false);
  EXPECT_EQ(game_mode_intervention.game_mode_info[0].resolution_downscale,
            1.0f);
  EXPECT_EQ(game_mode_intervention.game_mode_info[0].fps, 60.0f);
  EXPECT_EQ(game_mode_intervention.game_mode_info[1].mode, 3u);
  EXPECT_EQ(game_mode_intervention.game_mode_info[1].use_angle, true);
  EXPECT_EQ(game_mode_intervention.game_mode_info[1].resolution_downscale,
            0.4f);
  EXPECT_EQ(game_mode_intervention.game_mode_info[1].fps, 22.5f);
}

}  // namespace
}  // namespace perfetto
