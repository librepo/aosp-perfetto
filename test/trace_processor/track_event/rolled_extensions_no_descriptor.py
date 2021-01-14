#!/usr/bin/env python3
# Copyright (C) 2021 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

import synth_common
import sys

trace = synth_common.create_trace(True)
pool = trace.pool

packet = trace.add_packet()
event = packet.track_event

ext = pool.FindExtensionByName(
    "perfetto.protos.ChromeTrackEvent.chrome_app_state")

# 1 is value of ChromeAppState.APP_STATE_FOREGROUND enum.
# Used as a magic constant for simplicity here.
event.Extensions[ext] = 1

sys.stdout.buffer.write(trace.trace.SerializeToString())
