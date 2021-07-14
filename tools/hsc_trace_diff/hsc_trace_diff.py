import argparse
import glob
import os
import pandas
import sys
import statistics

from multiprocessing import Pool
from perfetto.trace_processor import TraceProcessor
from perfetto.trace_processor.protos import ProtoFactory


def modded_slice_name_snippet(slice_table):
  return """
CASE
  WHEN {}.name LIKE 'Choreographer#doFrame%' THEN 'Choreographer#doFrame'
  WHEN {}.name LIKE 'DrawFrames%' THEN 'DrawFrames'
  WHEN {}.name LIKE '/data/app%.apk' THEN 'APK load'
  WHEN {}.name LIKE 'OpenDexFilesFromOat%' THEN 'OpenDexFilesFromOat'
  WHEN {}.name LIKE 'Open oat file%' THEN 'Open oat file'
  ELSE {}.name
END
  """.format(slice_table, slice_table, slice_table, slice_table, slice_table,
             slice_table)


def compute_breakdown_tp(tp, process_name):
  startup = tp.metric(['android_startup'])

  # Verify there was only one startup in the trace
  launches = tp.query('SELECT * FROM launches').as_pandas_dataframe()
  if len(launches) == 0:
    raise Exception("Didn't find startup in trace")
  if len(launches) > 1:
    raise Exception('Found multiple startups in trace')

  tp.query("""
    DROP VIEW IF EXISTS modded_names
  """)

  tp.query("""
    CREATE VIEW modded_names AS
    SELECT
      slice.id,
      slice.depth,
      slice.stack_id,
      {} AS modded_name
    FROM slice
  """.format(modded_slice_name_snippet('slice')))

  tp.query("""
    DROP VIEW IF EXISTS thread_slice_stack
  """)

  tp.query("""
    CREATE VIEW thread_slice_stack AS
    SELECT
      efs.ts,
      efs.dur,
      IFNULL(n.stack_id, -1) AS stack_id,
      t.utid,
      IIF(efs.source_id IS NULL, '[No slice]', IFNULL(
        (
          SELECT GROUP_CONCAT(modded_name, ' > ')
          FROM (
            SELECT p.modded_name
            FROM ancestor_slice(efs.source_id) a
            JOIN modded_names p ON a.id = p.id
            ORDER BY p.depth
          )
        ) || ' > ' || n.modded_name,
        n.modded_name
      )) AS stack_name
    FROM launches
    JOIN experimental_flat_slice(launches.ts, launches.ts_end) efs
    LEFT JOIN modded_names n ON efs.source_id = n.id
    JOIN thread_track t ON t.id = efs.track_id
  """)

  tp.query("""
    DROP TABLE IF EXISTS thread_slice_stack_with_state
  """)

  tp.query("""
    CREATE VIRTUAL TABLE thread_slice_stack_with_state
    USING SPAN_JOIN(
      thread_slice_stack PARTITIONED utid,
      thread_state PARTITIONED utid
    )
  """)

  breakdown = tp.query("""
    SELECT
      thread.name AS thread_name,
      slice.stack_name,
      slice.state,
      SUM(slice.dur)/1e6 AS dur_sum
    FROM process
    JOIN thread USING (upid)
    JOIN thread_slice_stack_with_state slice USING (utid)
    WHERE
      process.name = '{}'
    GROUP BY thread.name, stack_id, state
    ORDER BY dur_sum DESC
  """.format(process_name)).as_pandas_dataframe()
  return (startup, breakdown)


def compute_breakdown(ctx):
  (shell_path, verbose, process_name, file) = ctx
  tp = TraceProcessor(file_path=file, bin_path=shell_path, verbose=verbose)
  (startup, breakdown) = compute_breakdown_tp(tp, process_name)
  tp.close()
  return (startup.SerializeToString(), breakdown)


def parse_metrics(protos, metric):
  metrics = protos.TraceMetrics()
  metrics.ParseFromString(metric)
  return metrics.android_startup.startup[0].to_first_frame.dur_ns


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
    before_out = p.map(
        compute_breakdown,
        map(
            lambda file: (args.shell_path, args.verbose, args.
                          before_process_name, file), before))

    print("Computing breakdown for after traces")
    after_out = p.map(
        compute_breakdown,
        map(
            lambda file: (args.shell_path, args.verbose, args.
                          after_process_name, file), after))

  protos = ProtoFactory()

  print("Computing representative for before traces")
  before_metrics = [parse_metrics(protos, metric) for (metric, _) in before_out]
  before_breakdowns = [breakdown for (_, breakdown) in before_out]
  (before_idx, _) = sorted(
      enumerate(before_metrics), key=lambda p: p[1])[len(before_metrics) // 2]

  print("Computing representative for after traces")
  after_metrics = [parse_metrics(protos, metric) for (metric, _) in after_out]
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
