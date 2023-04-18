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


class SurfaceFlingerTransactions(TestSuite):
  def test_has_expected_transactions_rows(self):
    return DiffTestBlueprint(
        trace=Path('surfaceflinger_transactions.textproto'),
        query="""
        SELECT
          id, timestamp
        FROM
          surfaceflinger_transactions;
        """,
        out=Csv("""
        "id","timestamp"
        0,5026749486096
        1,5026749486096
        """))

  def test_has_expected_transactions_args(self):
    return DiffTestBlueprint(
        trace=Path('surfaceflinger_transactions.textproto'),
        query="""
        SELECT
          args.key, args.display_value
        FROM
          surfaceflinger_transactions AS sft JOIN args ON sft.arg_set_id = args.arg_set_id
        WHERE sft.id = 0
        ORDER BY args.key;
        """,
        out=Csv("""
        "key","display_value"
        "elapsed_realtime_nanos","5026749486096"
        "transactions[0].layer_changes[0].buffer_crop","[NULL]"
        "transactions[0].layer_changes[0].buffer_data.buffer_id","5970004541445"
        "transactions[0].layer_changes[0].buffer_data.cached_buffer_id","5970004541445"
        "transactions[0].layer_changes[0].buffer_data.flags","7"
        "transactions[0].layer_changes[0].buffer_data.frame_number","2"
        "transactions[0].layer_changes[0].buffer_data.height","63"
        "transactions[0].layer_changes[0].buffer_data.pixel_format","PIXEL_FORMAT_RGBA_8888"
        "transactions[0].layer_changes[0].buffer_data.usage","2355"
        "transactions[0].layer_changes[0].buffer_data.width","63"
        "transactions[0].layer_changes[0].destination_frame.bottom","63"
        "transactions[0].layer_changes[0].destination_frame.right","63"
        "transactions[0].layer_changes[0].layer_id","113"
        "transactions[0].layer_changes[0].what","17631439233024"
        "transactions[0].post_time","5026734095390"
        "transactions[0].transaction_id","5970004542004"
        "transactions[0].uid","1000"
        "transactions[0].vsync_id","-1"
        "transactions[1].layer_changes[0].alpha","1.0"
        "transactions[1].layer_changes[0].layer_id","112"
        "transactions[1].layer_changes[0].mask","1"
        "transactions[1].layer_changes[0].matrix.dsdx","1.0"
        "transactions[1].layer_changes[0].matrix.dsdy","1.0"
        "transactions[1].layer_changes[0].what","34359738459"
        "transactions[1].layer_changes[0].x","296.5"
        "transactions[1].layer_changes[0].y","1937.5"
        "transactions[1].layer_changes[0].z","351001"
        "transactions[1].pid","1390"
        "transactions[1].post_time","5026733825329"
        "transactions[1].transaction_id","5970004542003"
        "transactions[1].uid","1000"
        "transactions[1].vsync_id","-1"
        "transactions[2].layer_changes[0].layer_id","112"
        "transactions[2].layer_changes[0].what","1"
        "transactions[2].layer_changes[0].x","295.5"
        "transactions[2].layer_changes[0].y","1930.5"
        "transactions[2].pid","1390"
        "transactions[2].post_time","5026736283134"
        "transactions[2].transaction_id","5970004542007"
        "transactions[2].uid","1000"
        "transactions[2].vsync_id","-1"
        "transactions[3].layer_changes[0].layer_id","112"
        "transactions[3].layer_changes[0].what","1"
        "transactions[3].layer_changes[0].x","293.5"
        "transactions[3].layer_changes[0].y","1909.5"
        "transactions[3].pid","1390"
        "transactions[3].post_time","5026741884940"
        "transactions[3].transaction_id","5970004542009"
        "transactions[3].uid","1000"
        "transactions[3].vsync_id","-1"
        "transactions[4].layer_changes[0].layer_id","112"
        "transactions[4].layer_changes[0].what","1"
        "transactions[4].layer_changes[0].x","285.5"
        "transactions[4].layer_changes[0].y","1875.5"
        "transactions[4].pid","1390"
        "transactions[4].post_time","5026746688122"
        "transactions[4].transaction_id","5970004542011"
        "transactions[4].uid","1000"
        "transactions[4].vsync_id","-1"
        "vsync_id","14974"
        """))
