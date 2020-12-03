#!/usr/bin/env python3
# Copyright (C) 2019 The Android Open Source Project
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

from os import sys

import inspect
import synth_common

trace = synth_common.create_trace()
print(trace)


def track_event(name=None, ts=None, track=None):
  packet = trace.add_packet(ts=ts)
  if name is not None:
    packet.track_event.name = name
  if track is not None:
    packet.track_event.track_uuid = track
  packet.trusted_packet_sequence_id = 0
  return packet


def track_descriptor(uuid, name, pid=None, tid=None):
  packet = trace.add_packet()
  track_descriptor = packet.track_descriptor
  track_descriptor.uuid = uuid
  track_descriptor.name = name
  track_descriptor.thread.pid = pid
  track_descriptor.thread.tid = tid
  return packet


def slice_begin(name, ts, track=None):
  packet = track_event(name, ts=ts, track=track)
  packet.track_event.type = 1
  return packet


def slice_end(ts, track=None):
  packet = track_event(ts=ts, track=track)
  packet.track_event.type = 2
  return packet


def rail_mode_slice(ts, dur, track, mode):
  mode_map = {"response": 1, "animation": 2, "idle": 3, "load": 4}
  packet = slice_begin("Scheduler.RAILMode", ts=ts, track=track)
  packet.track_event.chrome_renderer_scheduler_state.rail_mode = mode_map[mode]

  if dur >= 0:
    packet = slice_end(ts=ts + dur, track=track)


track1 = 1234
track2 = 4567

packet = track_descriptor(track1, "Renderer Thread 1", pid=0, tid=1)
packet = track_descriptor(track2, "Renderer Thread 2", pid=2, tid=3)
rail_mode_slice(ts=0, dur=10, track=track1, mode="response")
rail_mode_slice(ts=10, dur=20, track=track1, mode="load")
rail_mode_slice(ts=30, dur=-1, track=track1, mode="idle")
rail_mode_slice(ts=0, dur=10, track=track2, mode="animation")
rail_mode_slice(ts=10, dur=25, track=track2, mode="idle")
rail_mode_slice(ts=25, dur=10, track=track2, mode="animation")
rail_mode_slice(ts=35, dur=10, track=track2, mode="idle")

sys.stdout.buffer.write(trace.trace.SerializeToString())
