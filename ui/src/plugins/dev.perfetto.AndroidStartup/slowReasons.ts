// Copyright (C) 2024 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import {Trace} from '../../public/trace';
import {STR, LONG, NUM} from '../../trace_processor/query_result';
import {createQuerySliceTrack} from '../../components/tracks/query_slice_track';
import {TrackNode} from '../../public/workspace';

const SLOW_START_REASON_QUERY_PRECONDITIONS = `
  SELECT RUN_METRIC('android/android_startup.sql');
`;

// The container that keeps track of packages that have slow start reason.
interface Startup {
  // The startup id.
  id: number;
  // The package name.
  package: string;
  // Time start
  ts: bigint;
  // Time end
  ts_end: bigint;
}

// The log tag
const tag = 'SlowStartInsights';

/**
 * Returns a track node that contains slow start status
 * for the packages that started up in a trace.
 * @param trace The loaded trace.
 * @returns a track node with the slow start status.
 * `undefined` if there are no app startups detected.
 */
export async function slowReasonsTrack(
  trace: Trace,
): Promise<TrackNode | undefined> {
  const startups: Array<Startup> = [];
  const slowReasonTracks: Array<Promise<TrackNode>> = [];

  await trace.engine.query(SLOW_START_REASON_QUERY_PRECONDITIONS);
  // Find app startups
  let result = await trace.engine.query(
    `
        INCLUDE PERFETTO MODULE android.startup.startups;
        SELECT startup_id AS id, package, ts, ts_end
        FROM startup_view l
        WHERE EXISTS(
            SELECT *
            FROM UNNEST(l.slow_start_reason_with_details) r
            WHERE r.trace_slices IS NOT NULL);`,
    tag,
  );

  const it = result.iter({id: NUM, package: STR, ts: LONG, ts_end: LONG});
  for (; it.valid(); it.next()) {
    startups.push({
      id: it.id,
      package: it.package,
      ts: it.ts,
      ts_end: it.ts_end,
    });
  }

  if (startups.length === 0) {
    // Nothing interesting to report.
    return undefined;
  }

  for (const startup of startups) {
    const childTrack = slowReasonTrack(trace, startup);
    slowReasonTracks.push(childTrack);
  }

  // Create the slow reason track and also avoid re-querying.
  const sqlSource = startups
    .map((startup) => {
      return `SELECT
        ${startup.ts} AS ts,
        ${startup.ts_end - startup.ts} AS dur,
        ${startup.package} AS name
      `;
    })
    .join('UNION ALL '); // The trailing space is important.

  const uri = '/android_startups_slow_reasons';
  const title = 'Slow Startup Reasons';
  const track = await createQuerySliceTrack({
    trace: trace,
    uri: uri,
    data: {
      sqlSource: sqlSource,
      columns: ['ts', 'dur', 'name'],
    },
  });
  trace.tracks.registerTrack({
    uri,
    title,
    track,
  });
  const trackNode = new TrackNode({title, uri});
  for await (const slowReasonTrack of slowReasonTracks) {
    trackNode.addChildLast(slowReasonTrack);
  }
  return trackNode;
}

async function slowReasonTrack(
  trace: Trace,
  startup: Startup,
): Promise<TrackNode> {
  const sqlSource = `
    INCLUDE PERFETTO MODULE android.startup.startups;
    SELECT start_timestamp AS ts, end_timestamp - start_timestamp AS dur,
      slice_name AS name
    FROM(UNNEST(
      SELECT trace_slices
      FROM UNNEST(
          SELECT slow_start_reason_with_details
          FROM startup_view
          WHERE startup_id = ${startup.id})))
  `;
  const uri = `/android_startups/${startup.id}/slowreason`;
  const title = `Slow slices in (${startup.package})`;
  const track = await createQuerySliceTrack({
    trace: trace,
    uri: uri,
    data: {
      sqlSource: sqlSource,
      columns: ['ts', 'dur', 'name'],
    },
  });
  trace.tracks.registerTrack({
    uri,
    title,
    track,
  });
  return new TrackNode({title, uri});
}
