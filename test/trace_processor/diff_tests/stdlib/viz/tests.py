#!/usr/bin/env python3
# Copyright (C) 2023 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License a
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

from python.generators.diff_tests.testing import Path, DataPath, Metric
from python.generators.diff_tests.testing import Csv, Json, TextProto
from python.generators.diff_tests.testing import DiffTestBlueprint, TraceInjector
from python.generators.diff_tests.testing import TestSuite


class Viz(TestSuite):

  def test_track_event_tracks_ordering(self):
    return DiffTestBlueprint(
        trace=Path('track_event_tracks_ordering.textproto'),
        query="""
        SELECT
          id,
          parent_id,
          EXTRACT_ARG(source_arg_set_id, 'child_ordering') AS ordering,
          EXTRACT_ARG(source_arg_set_id, 'visualization_order_z_index') AS z_index
        FROM track
        """,
        out=Csv("""
        "id","parent_id","ordering","z_index"
        0,"[NULL]","explicit","[NULL]"
        1,0,"[NULL]",-10
        2,0,"[NULL]",-2
        3,0,"[NULL]",1
        4,0,"[NULL]",2
        5,2,"[NULL]","[NULL]"
        6,0,"[NULL]","[NULL]"
        7,"[NULL]","[NULL]","[NULL]"
        8,7,"[NULL]","[NULL]"
        9,"[NULL]","[NULL]","[NULL]"
        10,"[NULL]","[NULL]","[NULL]"
        11,"[NULL]","[NULL]","[NULL]"
        12,0,"[NULL]","[NULL]"
        """))

  def test_all_tracks_ordered(self):
    return DiffTestBlueprint(
        trace=Path('track_event_tracks_ordering.textproto'),
        query="""
        INCLUDE PERFETTO MODULE viz.summary.tracks;
        SELECT id, name, parent_id, order_id 
        FROM _all_tracks_ordered
        ORDER BY id;
        """,
        out=Csv("""
        "id","name","parent_id","order_id"
        0,"[NULL]","[NULL]",1
        1,"[NULL]",0,1
        2,"[NULL]",0,2
        3,"async",0,3
        4,"async2",0,4
        5,"async3",2,6
        6,"[NULL]",0,5
        7,"[NULL]","[NULL]",2
        8,"[NULL]",7,7
        9,"Default Track","[NULL]",5
        10,"[NULL]","[NULL]",3
        11,"[NULL]","[NULL]",4
        12,"event_and_track_async3",0,6
        """))

  def test_thread_tracks_summary(self):
    return DiffTestBlueprint(
        trace=Path('track_event_tracks_ordering.textproto'),
        query="""
        INCLUDE PERFETTO MODULE viz.summary.tracks;
        SELECT utid, parent_id, name, track_ids, order_id
        FROM _thread_track_summary_by_utid_and_name;
        """,
        out=Csv("""
        "utid","parent_id","name","track_ids","order_id"
        2,0,"[NULL]","1",1
        3,0,"[NULL]","2",2
        4,0,"[NULL]","6",5
        6,7,"[NULL]","8",7
        """))

  def test_process_tracks_summary(self):
    return DiffTestBlueprint(
        trace=Path('track_event_tracks_ordering.textproto'),
        query="""
        INCLUDE PERFETTO MODULE viz.summary.tracks;
        SELECT id, upid, parent_id, name, track_ids, order_id
        FROM _process_track_summary_by_upid_and_parent_id_and_name;
        """,
        out=Csv("""
        "id","upid","parent_id","name","track_ids","order_id"
        0,1,"[NULL]","[NULL]","0",1
        3,1,0,"async","3",3
        4,1,0,"async2","4",4
        12,1,0,"event_and_track_async3","12",6
        7,2,"[NULL]","[NULL]","7,11",2
        """))