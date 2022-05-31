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

#include <stdio.h>

#include <string>
#include <vector>

#include "perfetto/ext/base/pipe.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace/android/android_game_intervention_list.gen.h"
#include "protos/perfetto/trace/android/android_game_intervention_list.pbzero.h"
#include "src/traced/probes/android_game_intervention_list/android_game_intervention_list_parser.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace {

TEST(AndroidGameInterventionListDataSourceTest,
     ParseLineAllModesAllInterventions) {
  char kLine[] =
      "com.test.app 1234 1 2 "
      "angle=0,scaling=1.0,fps=60 "
      "3 angle=1,scaling=0.4,fps=22.5\n";
  AndroidGameIntervention android_game_intervention;
  ASSERT_TRUE(
      ReadAndroidGameInterventionListLine(kLine, &android_game_intervention));
  EXPECT_EQ(android_game_intervention.name, "com.test.app");
  EXPECT_EQ(android_game_intervention.uid, 1234ul);
  EXPECT_EQ(android_game_intervention.current_mode, 1u);
  EXPECT_EQ(android_game_intervention.available_mode_count, 2u);
  EXPECT_EQ(android_game_intervention.game_mode_info[0].mode, 2u);
  EXPECT_EQ(android_game_intervention.game_mode_info[0].use_angle, false);
  EXPECT_EQ(android_game_intervention.game_mode_info[0].resolution_downscale,
            1.0);
  EXPECT_EQ(android_game_intervention.game_mode_info[0].fps, 60.0);
  EXPECT_EQ(android_game_intervention.game_mode_info[1].mode, 3u);
  EXPECT_EQ(android_game_intervention.game_mode_info[1].use_angle, true);
  EXPECT_EQ(android_game_intervention.game_mode_info[1].resolution_downscale,
            0.4);
  EXPECT_EQ(android_game_intervention.game_mode_info[1].fps, 22.5);
}

TEST(AndroidGameInterventionListDataSourceTest,
     ParseLineOneModeAllInterventions) {
  char kLine[] =
      "com.test.app 1234 1 2 "
      "angle=0,scaling=1.0,fps=60\n";
  AndroidGameIntervention android_game_intervention;
  ASSERT_TRUE(
      ReadAndroidGameInterventionListLine(kLine, &android_game_intervention));
  EXPECT_EQ(android_game_intervention.name, "com.test.app");
  EXPECT_EQ(android_game_intervention.uid, 1234ul);
  EXPECT_EQ(android_game_intervention.current_mode, 1u);
  EXPECT_EQ(android_game_intervention.available_mode_count, 1u);
  EXPECT_EQ(android_game_intervention.game_mode_info[0].mode, 2u);
  EXPECT_EQ(android_game_intervention.game_mode_info[0].use_angle, false);
  EXPECT_EQ(android_game_intervention.game_mode_info[0].resolution_downscale,
            1.0);
  EXPECT_EQ(android_game_intervention.game_mode_info[0].fps, 60.0);
}

TEST(AndroidGameInterventionListDataSourceTest,
     ParseLineAllModesOneIntervention) {
  char kLine[] =
      "com.test.app 1234 1 "
      "2 fps=60 "
      "3 angle=1 \n";
  /*
   * When an intervention is not set in android_game_intervention.list,
   * it means it's in default value, which are:
   * use_angle = false
   * resolution_downscale = 1.0f
   * fps = 0.0f
   */
  AndroidGameIntervention android_game_intervention;
  ASSERT_TRUE(
      ReadAndroidGameInterventionListLine(kLine, &android_game_intervention));
  EXPECT_EQ(android_game_intervention.name, "com.test.app");
  EXPECT_EQ(android_game_intervention.uid, 1234ul);
  EXPECT_EQ(android_game_intervention.current_mode, 1u);
  EXPECT_EQ(android_game_intervention.available_mode_count, 2u);
  EXPECT_EQ(android_game_intervention.game_mode_info[0].mode, 2u);
  EXPECT_EQ(android_game_intervention.game_mode_info[0].use_angle, false);
  EXPECT_EQ(android_game_intervention.game_mode_info[0].resolution_downscale,
            1.0);
  EXPECT_EQ(android_game_intervention.game_mode_info[0].fps, 60.0);
  EXPECT_EQ(android_game_intervention.game_mode_info[1].mode, 3u);
  EXPECT_EQ(android_game_intervention.game_mode_info[1].use_angle, true);
  EXPECT_EQ(android_game_intervention.game_mode_info[1].resolution_downscale,
            1.0);
  EXPECT_EQ(android_game_intervention.game_mode_info[1].fps, 0.0);
}

TEST(AndroidGameInterventionListDataSourceTest, EmptyNameFilterIncludesAll) {
  char kLine[] =
      "com.test.one 1000 0\n"
      "com.test.two 1001 1\n"
      "com.test.three 1002 2\n";

  auto pipe = base::Pipe::Create();
  PERFETTO_CHECK(write(pipe.wr.get(), kLine, sizeof(kLine) - 1) ==
                 sizeof(kLine) - 1);
  pipe.wr.reset();
  auto file_stream = base::ScopedFstream(fdopen(pipe.rd.get(), "r"));
  pipe.rd.release();

  protozero::HeapBuffered<protos::pbzero::AndroidGameInterventionList>
      android_game_intervention_list;
  std::vector<std::string> name_fileter = {};

  ASSERT_TRUE(
      AndroidGameInterventionListDataSource::
          ParseAndroidGameInterventionListStream(
              android_game_intervention_list.get(), file_stream, name_fileter));
  protos::gen::AndroidGameInterventionList
      parsed_android_game_intervention_list;
  parsed_android_game_intervention_list.ParseFromString(
      android_game_intervention_list.SerializeAsString());

  EXPECT_FALSE(parsed_android_game_intervention_list.read_error());
  EXPECT_FALSE(parsed_android_game_intervention_list.parse_error());

  EXPECT_EQ(parsed_android_game_intervention_list.game_packages_size(), 3);
  EXPECT_EQ(parsed_android_game_intervention_list.game_packages()[0].name(),
            "com.test.one");
  EXPECT_EQ(parsed_android_game_intervention_list.game_packages()[0].uid(),
            1000ul);
  EXPECT_EQ(
      parsed_android_game_intervention_list.game_packages()[0].current_mode(),
      0u);
  EXPECT_EQ(parsed_android_game_intervention_list.game_packages()[1].name(),
            "com.test.two");
  EXPECT_EQ(parsed_android_game_intervention_list.game_packages()[1].uid(),
            1001ul);
  EXPECT_EQ(
      parsed_android_game_intervention_list.game_packages()[1].current_mode(),
      1u);
  EXPECT_EQ(parsed_android_game_intervention_list.game_packages()[2].name(),
            "com.test.three");
  EXPECT_EQ(parsed_android_game_intervention_list.game_packages()[2].uid(),
            1002ul);
  EXPECT_EQ(
      parsed_android_game_intervention_list.game_packages()[2].current_mode(),
      2u);
}

TEST(AndroidGameInterventionListDataSourceTest, NonEmptyNameFilter) {
  char kLine[] =
      "com.test.one 1000 0\n"
      "com.test.two 1001 1\n"
      "com.test.three 1002 2\n";

  auto pipe = base::Pipe::Create();
  PERFETTO_CHECK(write(pipe.wr.get(), kLine, sizeof(kLine) - 1) ==
                 sizeof(kLine) - 1);
  pipe.wr.reset();
  auto file_stream = base::ScopedFstream(fdopen(pipe.rd.get(), "r"));
  pipe.rd.release();

  protozero::HeapBuffered<protos::pbzero::AndroidGameInterventionList>
      android_game_intervention_list;
  std::vector<std::string> name_fileter = {"com.test.one", "com.test.three"};

  ASSERT_TRUE(
      AndroidGameInterventionListDataSource::
          ParseAndroidGameInterventionListStream(
              android_game_intervention_list.get(), file_stream, name_fileter));
  protos::gen::AndroidGameInterventionList
      parsed_android_game_intervention_list;
  parsed_android_game_intervention_list.ParseFromString(
      android_game_intervention_list.SerializeAsString());

  EXPECT_FALSE(parsed_android_game_intervention_list.read_error());
  EXPECT_FALSE(parsed_android_game_intervention_list.parse_error());

  EXPECT_EQ(parsed_android_game_intervention_list.game_packages_size(), 2);
  EXPECT_EQ(parsed_android_game_intervention_list.game_packages()[0].name(),
            "com.test.one");
  EXPECT_EQ(parsed_android_game_intervention_list.game_packages()[0].uid(),
            1000ul);
  EXPECT_EQ(
      parsed_android_game_intervention_list.game_packages()[0].current_mode(),
      0u);
  EXPECT_EQ(parsed_android_game_intervention_list.game_packages()[1].name(),
            "com.test.three");
  EXPECT_EQ(parsed_android_game_intervention_list.game_packages()[1].uid(),
            1002ul);
  EXPECT_EQ(
      parsed_android_game_intervention_list.game_packages()[1].current_mode(),
      2u);
}

}  // namespace
}  // namespace perfetto
