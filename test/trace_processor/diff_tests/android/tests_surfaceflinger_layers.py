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

from python.generators.diff_tests.testing import Path
from python.generators.diff_tests.testing import Csv
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite


class SurfaceFlingerLayers(TestSuite):
  def test_has_expected_snapshot_rows(self):
    return DiffTestBlueprint(
        trace=Path('surfaceflinger_layers.textproto'),
        query="""
        SELECT
          id, timestamp
        FROM
          surfaceflinger_layers_snapshot;
        """,
        out=Csv("""
        "id","timestamp"
        0,5021787573781
        1,5029669197116
        """))

  def test_has_expected_snapshot_args(self):
    return DiffTestBlueprint(
        trace=Path('surfaceflinger_layers.textproto'),
        query="""
        SELECT
          args.key, args.display_value
        FROM
          surfaceflinger_layers_snapshot AS sfs JOIN args ON sfs.arg_set_id = args.arg_set_id
        WHERE sfs.id = 0 and args.key != "hwc_blob"
        ORDER BY args.key;
        """,
        out=Csv("""
        "key","display_value"
        "displays[0].id","4619827677550801152"
        "displays[0].layer_stack_space_rect.bottom","2400"
        "displays[0].layer_stack_space_rect.right","1080"
        "displays[0].name","Common Panel"
        "displays[0].size.h","2400"
        "displays[0].size.w","1080"
        "displays[0].transform","[NULL]"
        "elapsed_realtime_nanos","5021787573781"
        "vsync_id","14959"
        "where","visibleRegionsDirty"
        """))

  def test_has_expected_layer_rows(self):
    return DiffTestBlueprint(
        trace=Path('surfaceflinger_layers.textproto'),
        query="""
        SELECT
          id, snapshot_id, type
        FROM
          surfaceflinger_layer;
        """,
        out=Csv("""
        "id","snapshot_id","type"
        0,0,"surfaceflinger_layer"
        1,0,"surfaceflinger_layer"
        2,1,"surfaceflinger_layer"
        3,1,"surfaceflinger_layer"
        """))

  def test_has_expected_layer_args(self):
    return DiffTestBlueprint(
        trace=Path('surfaceflinger_layers.textproto'),
        query="""
        SELECT
          args.key, args.display_value
        FROM
          surfaceflinger_layer AS sfl JOIN args ON sfl.arg_set_id = args.arg_set_id
        WHERE sfl.id = 0
        ORDER BY args.key;
        """,
        out=Csv("""
        "key","display_value"
        "bounds.bottom","24000.0"
        "bounds.left","-10800.0"
        "bounds.right","10800.0"
        "bounds.top","-24000.0"
        "children[0]","4"
        "children[1]","35"
        "children[2]","43"
        "children[3]","45"
        "children[4]","44"
        "children[5]","79"
        "children[6]","89"
        "color.a","1.0"
        "color.b","-1.0"
        "color.g","-1.0"
        "color.r","-1.0"
        "crop.bottom","-1"
        "crop.right","-1"
        "dataspace","BT709 sRGB Full range"
        "destination_frame.bottom","-1"
        "destination_frame.right","-1"
        "flags","2"
        "id","3"
        "invalidate","true"
        "name","Display 0 name="Built-in Screen"#3"
        "owner_uid","1000"
        "parent","-1"
        "pixel_format","Unknown/None"
        "requested_color.a","1.0"
        "requested_color.b","-1.0"
        "requested_color.g","-1.0"
        "requested_color.r","-1.0"
        "requested_transform","[NULL]"
        "screen_bounds.bottom","24000.0"
        "screen_bounds.left","-10800.0"
        "screen_bounds.right","10800.0"
        "screen_bounds.top","-24000.0"
        "source_bounds.bottom","24000.0"
        "source_bounds.left","-10800.0"
        "source_bounds.right","10800.0"
        "source_bounds.top","-24000.0"
        "transform","[NULL]"
        "type","Layer"
        "z_order_relative_of","-1"
        """))
