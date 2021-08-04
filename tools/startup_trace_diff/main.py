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
import glob
import os
import pandas
import sys

from multiprocessing import Pool

from perfetto.slice_breakdown import compute_breakdown
from perfetto.trace_processor import TraceProcessor


class BreakdownArgs:

  def __init__(self, args, process_name, file):
    self.package_name = args.package_name
    self.shell_path = args.shell_path
    self.verbose = args.verbose
    self.process_name = process_name
    self.file = file


def compute_mp_breakdown(breakdown_args):
  tp = TraceProcessor(
      file_path=breakdown_args.file,
      bin_path=breakdown_args.shell_path,
      verbose=breakdown_args.verbose)
  tp.metric(['android_startup'])

  # Verify there was only one startup in the trace matching the package
  # name.
  launches = tp.query('''
    SELECT
      ts,
      ts_end,
      dur
    FROM launches
    WHERE package = '{}'
  '''.format(breakdown_args.package_name)).as_pandas_dataframe()
  if len(launches) == 0:
    raise Exception("Didn't find startup in trace")
  if len(launches) > 1:
    raise Exception("Found multiple startups for specified package name")

  start = launches['ts'][0]
  end = launches['ts_end'][0]
  dur = launches['dur'][0]

  breakdown = compute_breakdown(tp, start, end, breakdown_args.process_name)
  tp.close()

  return (dur, breakdown)


def compute_difference(r, s):
  r_map = {}
  breakdown_dims = ['thread_name', 'stack_name', 'state']

  for _, row in r.iterrows():
    r_sum = row['dur_sum']

    key = tuple(row[k] for k in breakdown_dims)
    r_map[key] = r_sum

  df = pandas.DataFrame(columns=breakdown_dims + ['r_sum', 's_sum', 'diff'])
  for _, row in s.iterrows():
    key = tuple(row[k] for k in breakdown_dims)
    s_sum = row['dur_sum']

    r_sum = r_map.pop(key, None)
    if r_sum is None:
      df.loc[len(df)] = key + (None, s_sum, None)
    else:
      df.loc[len(df)] = key + (r_sum, s_sum, s_sum - r_sum)

  for key, r_sum in r_map.items():
    df.loc[len(df)] = key + (r_sum, None, None)

  return df.sort_values('diff', ascending=False)


def main():
  parser = argparse.ArgumentParser()
  parser.add_argument('--before', required=True)
  parser.add_argument('--after', required=True)
  parser.add_argument('--package-name', required=True)
  parser.add_argument('--before-process-name', required=True)
  parser.add_argument('--after-process-name', required=True)
  parser.add_argument('--shell-path', default=None)
  parser.add_argument('--verbose', action='store_true', default=False)
  parser.add_argument('--out-csv', default=None)
  args = parser.parse_args()

  before = glob.glob(os.path.join(args.before, '*.trace'))
  after = glob.glob(os.path.join(args.after, '*.trace'))

  with Pool(32) as p:
    print("Computing breakdown for before traces")
    before_in = map(lambda f: BreakdownArgs(args, args.before_process_name, f),
                    before)
    before_out = p.map(compute_mp_breakdown, before_in)

    print("Computing breakdown for after traces")
    after_in = map(lambda f: BreakdownArgs(args, args.after_process_name, f),
                   after)
    after_out = p.map(compute_mp_breakdown, after_in)

  print("Computing representative for before traces")
  before_metrics = [dur for (dur, _) in before_out]
  before_breakdowns = [breakdown for (_, breakdown) in before_out]
  (before_idx, _) = sorted(
      enumerate(before_metrics), key=lambda p: p[1])[len(before_metrics) // 2]

  print("Computing representative for after traces")
  after_metrics = [dur for (dur, _) in after_out]
  after_breakdowns = [breakdown for (_, breakdown) in before_out]
  (after_idx, _) = sorted(
      enumerate(after_metrics), key=lambda p: p[1])[len(after_metrics) // 2]

  diff = compute_difference(before_breakdowns[before_idx],
                            after_breakdowns[after_idx])
  if args.out_csv:
    diff_csv = diff.to_csv(index=False)
    if args.out_csv == '-':
      sys.stdout.write(diff_csv)
    else:
      with open(args.out_csv, 'w+') as out:
        out.write(diff_csv)

  return 0


if __name__ == '__main__':
  exit(main())
