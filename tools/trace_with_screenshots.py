#!/usr/bin/env python3
# Copyright (C) 2023 The Android Open Source Project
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

import argparse
import base64
import contextlib
import cv2
import glob
import logging
import os
import signal
import struct
import subprocess
import sys
import time

from datetime import datetime
from typing import List

from google.protobuf import descriptor_pb2
from google.protobuf import message_factory
from google.protobuf.descriptor_pool import DescriptorPool


def create_message_factory(message_type, desc_pool):
  message_desc = desc_pool.FindMessageTypeByName(message_type)
  if hasattr(message_factory, 'GetMessageClass'):
    return message_factory.GetMessageClass(message_desc)
  return message_factory.MessageFactory().GetPrototype(message_desc)


def intialize_and_get_descriptor_pool():
  pool = DescriptorPool()

  def get_resource(file: str) -> bytes:
    ws = os.path.dirname(__file__)
    ws = os.path.join(ws, '../python/perfetto/trace_processor')
    with open(os.path.join(ws, file), 'rb') as x:
      return x.read()

  tp_desc = get_resource('perfetto_trace.descriptor')
  tp_file_desc_set_pb2 = descriptor_pb2.FileDescriptorSet()
  tp_file_desc_set_pb2.MergeFromString(tp_desc)

  for f_desc_pb2 in tp_file_desc_set_pb2.file:
    pool.Add(f_desc_pb2)
  return pool


desc_pool = intialize_and_get_descriptor_pool()

PerfettoTrace = create_message_factory('perfetto.protos.Trace', desc_pool)
TracePacket = create_message_factory('perfetto.protos.TracePacket', desc_pool)
TrackEvent = create_message_factory('perfetto.protos.TrackEvent', desc_pool)


def nsTimestampToString(ts):
  dt = datetime.fromtimestamp(ts // 1000000000)
  s = dt.strftime('%Y-%m-%d %H:%M:%S')
  s += '.' + str(int(ts % 1000000000)).zfill(9)
  return s


'''
Parses metadata as specified here:
https://cs.android.com/android/platform/superproject/main/+/main:frameworks/av/cmds/screenrecord/screenrecord.cpp;drc=4ffaa532bc3c3000fc96423c6c0c9d4b076a9ccb;l=412
'''


def get_timestamps_from_video(video_path: str):
  file = open(video_path, 'rb')
  ba = bytearray(file.read())
  magic_string = bytearray('#VV1NSC0PET1ME2#', 'ascii')
  magic_start = -1
  # Reverse loop, since metadata is written at the end of the file.
  for i in range(len(ba) - len(magic_string), -1, -1):
    if ba[i:i + len(magic_string)] == magic_string:
      magic_start = i
      break
  assert magic_start != -1, "Could not find winscope metadata in the video"
  datastart = magic_start + len(magic_string)

  # Next 4 bytes contain metadata version number, unsigned integer in little
  # endian order.
  metadata_version = struct.unpack('<I', ba[datastart:datastart + 4])[0]
  datastart += 4
  logging.debug('metadata_version: ', metadata_version)

  # Next 8 bytes contain realtime-to-elapsed time offset in nanoseconds: signed
  # integer in litle endian order.
  timestamp_offset = struct.unpack('<q', ba[datastart:datastart + 8])[0]
  datastart += 8
  logging.debug('timestamp_offset: ', nsTimestampToString(timestamp_offset))

  # Next 4 bytes contain number of frames, unsigned integer in little endian.
  num_frames = struct.unpack('<I', ba[datastart:datastart + 4])[0]
  datastart += 4
  logging.debug('num_frames: ', num_frames)

  # Read timestamps of frames. The timestamps are converted to BOOTTIME before
  # writing to metadata. Each timestamp is an 8 byte signed integer in little
  # endian order.
  timeline = []
  for i in range(num_frames):
    timestamp = struct.unpack('<q', ba[datastart:datastart + 8])[0]
    timeline.append(timestamp)
    datastart += 8
  file.close()
  return timeline


def add_trace_packet(trace, b64_img, timestamp_ns, ind):
  if ind == 0:
    packet0 = trace.packet.add()
    packet0.trusted_packet_sequence_id = 979
    packet0.first_packet_on_sequence = True
    packet0.sequence_flags = TracePacket.SEQ_INCREMENTAL_STATE_CLEARED
    packet0.timestamp_clock_id = 6  # BUILTIN_CLOCK_REALTIME
  packet = trace.packet.add()
  packet.trusted_packet_sequence_id = 979
  packet.sequence_flags = TracePacket.SEQ_NEEDS_INCREMENTAL_STATE
  packet.timestamp = timestamp_ns
  packet.timestamp_clock_id = 6  # BUILTIN_CLOCK_REALTIME
  assert not packet.HasField('track_event')
  track_event = packet.track_event
  annotation = packet.track_event.debug_annotations.add()
  annotation.name = 'b64_img_data'
  annotation.string_value = b64_img
  track_event.name = 'Screenshot'
  track_event.type = TrackEvent.TYPE_INSTANT


def add_screenshots(trace_path: str, video_path: str,
                    trace_output_path: str) -> None:
  ns_timestamps = get_timestamps_from_video(video_path)

  f = open(trace_path, 'rb')
  trace = PerfettoTrace.FromString(f.read())

  vidcap = cv2.VideoCapture(video_path)
  count = 0
  jpg_as_text = ''
  while True:
    success, image = vidcap.read()
    if not success:
      break
    success, buffer = cv2.imencode('.jpg', image)
    jpg_as_text = base64.b64encode(buffer)
    add_trace_packet(trace, jpg_as_text, ns_timestamps[count], count)
    count += 1

  logging.info(f'Writing final trace at: {trace_output_path}')
  with open(trace_output_path, 'wb') as newtrace:
    newtrace.write(trace.SerializeToString())
