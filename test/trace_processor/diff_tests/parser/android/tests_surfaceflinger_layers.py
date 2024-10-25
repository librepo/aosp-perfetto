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

  def test_snapshot_table(self):
    return DiffTestBlueprint(
        trace=Path('surfaceflinger_layers.textproto'),
        query="""
        SELECT
          id, ts
        FROM
          surfaceflinger_layers_snapshot;
        """,
        out=Csv("""
        "id","ts"
        0,2748300281655
        1,2749500341063
        """))

  def test_snapshot_args(self):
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
        "displays[0].is_virtual","false"
        "displays[0].layer_stack","0"
        "displays[0].layer_stack_space_rect.bottom","2400"
        "displays[0].layer_stack_space_rect.left","0"
        "displays[0].layer_stack_space_rect.right","1080"
        "displays[0].layer_stack_space_rect.top","0"
        "displays[0].name","Common Panel"
        "displays[0].size.h","2400"
        "displays[0].size.w","1080"
        "displays[0].transform.type","0"
        "elapsed_realtime_nanos","2748300281655"
        "vsync_id","24766"
        "where","visibleRegionsDirty"
        """))

  def test_layer_table(self):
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

  def test_default_args(self):
    return DiffTestBlueprint(
        trace=Path('surfaceflinger_layers.textproto'),
        query="""
        SELECT flat_key, key, int_value, string_value, real_value
          from default_args('surfaceflinger_layers_snapshot') AS sfl
        WHERE sfl.arg_set_id=196 ORDER BY key
        """,
        out=Csv("""
        "flat_key","key","int_value","string_value","real_value"
        displays.dpi_x,displays[0].dpi_x,[NULL],[NULL],0.000000
        displays.dpi_y,displays[0].dpi_y,[NULL],[NULL],0.000000
        displays.is_virtual,displays[0].is_virtual,0,[NULL],[NULL]
        displays.layer_stack,displays[0].layer_stack,0,[NULL],[NULL]
        displays.layer_stack_space_rect.left,displays[0].layer_stack_space_rect.left,0,[NULL],[NULL]
        displays.layer_stack_space_rect.top,displays[0].layer_stack_space_rect.top,0,[NULL],[NULL]
        displays.transform.dsdx,displays[0].transform.dsdx,[NULL],[NULL],0.000000
        displays.transform.dsdy,displays[0].transform.dsdy,[NULL],[NULL],0.000000
        displays.transform.dtdx,displays[0].transform.dtdx,[NULL],[NULL],0.000000
        displays.transform.dtdy,displays[0].transform.dtdy,[NULL],[NULL],0.000000
        displays.transform.type,displays[0].transform.type,0,[NULL],[NULL]
        displays.dpi_x,displays[1].dpi_x,[NULL],[NULL],0.000000
        displays.dpi_y,displays[1].dpi_y,[NULL],[NULL],0.000000
        displays.layer_stack,displays[1].layer_stack,0,[NULL],[NULL]
        displays.layer_stack_space_rect.left,displays[1].layer_stack_space_rect.left,0,[NULL],[NULL]
        displays.layer_stack_space_rect.top,displays[1].layer_stack_space_rect.top,0,[NULL],[NULL]
        displays.transform.dsdx,displays[1].transform.dsdx,[NULL],[NULL],0.000000
        displays.transform.dsdy,displays[1].transform.dsdy,[NULL],[NULL],0.000000
        displays.transform.dtdx,displays[1].transform.dtdx,[NULL],[NULL],0.000000
        displays.transform.dtdy,displays[1].transform.dtdy,[NULL],[NULL],0.000000
        displays.transform.type,displays[1].transform.type,0,[NULL],[NULL]
        hwc_blob,hwc_blob,[NULL],[NULL],[NULL]
        missed_entries,missed_entries,0,[NULL],[NULL]
        """))