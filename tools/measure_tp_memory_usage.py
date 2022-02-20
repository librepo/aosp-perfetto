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

import argparse
import os
import signal
import subprocess

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def do_run(args, dump_at_max: bool):
  profile_args = [
      os.path.join(ROOT_DIR, 'tools', 'heap_profile'), '-i', '1', '-n',
      'trace_processor_shell', '--print-config'
  ]
  if dump_at_max:
    profile_args.append('--dump-at-max')
  config = subprocess.check_output(profile_args)

  perfetto_args = [
      os.path.join(args.out, 'perfetto'), '-c', '-', '--txt', '-o',
      os.path.join(args.result,
                   args.result_prefix + ('max' if dump_at_max else 'rest'))
  ]
  profile = subprocess.Popen(perfetto_args, stdin=subprocess.PIPE)
  profile.stdin.write(config)
  profile.stdin.close()

  print('Ctrl-D when trace loaded to close TP')
  env = {'LD_PRELOAD': os.path.join(args.out, 'libheapprofd_glibc_preload.so')}
  tp = subprocess.Popen([
      os.path.join(args.out, 'trace_processor_shell'), '--no-ftrace-raw',
      args.trace_file
  ],
                        stdin=subprocess.PIPE,
                        env=env)

  try:
    input()
  except EOFError:
    pass

  profile.send_signal(signal.SIGINT)
  profile.wait()

  tp.stdin.close()
  tp.wait()


def main():
  parser = argparse.ArgumentParser()
  parser.add_argument('--out', type=str, help='Out directory', required=True)
  parser.add_argument(
      '--result', type=str, help='Result directory', required=True)
  parser.add_argument(
      '--result-prefix', type=str, help='Result file prefix', required=True)
  parser.add_argument('trace_file', type=str, help='Path to trace')
  args = parser.parse_args()

  traced = subprocess.Popen([os.path.join(args.out, 'traced')])
  do_run(args, True)
  do_run(args, False)

  traced.send_signal(signal.SIGINT)
  traced.wait()


if __name__ == "__main__":
  main()
