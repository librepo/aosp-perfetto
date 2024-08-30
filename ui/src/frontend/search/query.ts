import {LONG, NUM} from '../../public';
import {escapeSearchQuery} from '../../trace_processor/query_utils';
import {getEngine} from '../get_engine';
import {
  SearchResultData,
  SearchSqlSource,
  SearchTimelineResults,
  SearchTimelineSource,
} from './search_result';

export function searchResultSqlTableName(
  searchId: number,
  source: SearchSqlSource,
): string {
  return `_search_result_${searchId}_${source}`;
}

export async function executeSearchQuery(
  search: string,
  searchId: number,
): Promise<SearchResultData> {
  const searchLiteral = escapeSearchQuery(search);
  const maybeInt = parseInt(search);
  const searchTermAsIntMatches: (name: string) => string = isNaN(maybeInt)
    ? () => 'FALSE'
    : (name) => `${name} = ${maybeInt}`;

  const query = `
    CREATE PERFETTO TABLE ${searchResultSqlTableName(searchId, 'thread')} AS
    WITH data AS (
      SELECT id, 'name' as match_type
      FROM thread
      WHERE name GLOB ${searchLiteral}
      UNION ALL
      SELECT id, 'id' as match_type
      FROM thread
      WHERE ${searchTermAsIntMatches('id')}
      UNION ALL
      SELECT id, 'tid' as match_type
      FROM thread
      WHERE ${searchTermAsIntMatches('tid')}
    )
    SELECT id FROM data
    ORDER BY id;

    CREATE PERFETTO TABLE ${searchResultSqlTableName(searchId, 'process')} AS
    WITH data AS (
      SELECT id, 'name' as match_type
      FROM process
      WHERE name GLOB ${searchLiteral}
      UNION ALL
      SELECT id, 'id' as match_type
      FROM process
      WHERE ${searchTermAsIntMatches('id')}
      UNION ALL
      SELECT id, 'pid' as match_type
      FROM process
      WHERE ${searchTermAsIntMatches('pid')}
    )
    SELECT * FROM data
    ORDER BY id;

    CREATE PERFETTO TABLE ${searchResultSqlTableName(searchId, 'slice')} AS
    WITH data AS (
      SELECT id, 'name' as match_type, NULL as matching_arg
      FROM slice
      WHERE name GLOB ${searchLiteral}
      UNION ALL
      SELECT id, 'id' as match_type, NULL as matching_arg
      FROM slice
      WHERE ${searchTermAsIntMatches('id')}
      UNION ALL
      SELECT slice.id, 'arg_value' as match_type, args.key as matching_arg
      FROM slice
      JOIN args USING (arg_set_id)
      WHERE args.string_value GLOB ${searchLiteral}
      UNION ALL
      SELECT slice.id, 'arg_key' as match_type, args.key as matching_arg
      FROM slice
      JOIN args USING (arg_set_id)
      WHERE args.key GLOB ${searchLiteral}
    )
    SELECT * FROM data
    ORDER BY id;

    CREATE PERFETTO TABLE ${searchResultSqlTableName(searchId, 'sched')} AS
    SELECT id, 'id' as match_type
    FROM sched
    WHERE ${searchTermAsIntMatches('id')}
    ORDER BY id;

    CREATE PERFETTO TABLE ${searchResultSqlTableName(searchId, 'thread_state')} AS
    SELECT id, 'id' as match_type
    FROM thread_state
    WHERE ${searchTermAsIntMatches('id')}
    ORDER BY id;

    CREATE PERFETTO TABLE ${searchResultSqlTableName(searchId, 'android_logs')} AS
    SELECT id, 'log' as match_type
    FROM android_logs
    WHERE msg GLOB ${searchLiteral}
    ORDER BY id;

    WITH timeline_results AS (
      SELECT id, ts, dur, ${SearchTimelineSource.SLICE} as source, track_id
      FROM slice
      WHERE (id IN (SELECT id FROM ${searchResultSqlTableName(searchId, 'slice')}))
      UNION ALL
      SELECT id, ts, dur, ${SearchTimelineSource.SCHED} as source, cpu as track_id
      FROM sched
      WHERE (id IN (SELECT id FROM ${searchResultSqlTableName(searchId, 'sched')}))
      UNION ALL
      SELECT id, ts, dur, ${SearchTimelineSource.THREAD_STATE} as source, utid as track_id
      FROM thread_state
      WHERE (id IN (SELECT id FROM ${searchResultSqlTableName(searchId, 'thread_state')}))
      UNION ALL
      SELECT id, ts, 0 as dur, ${SearchTimelineSource.ANDROID_LOGS} as source, 0 as track_id
      FROM android_logs
      WHERE (id IN (SELECT id FROM ${searchResultSqlTableName(searchId, 'android_logs')}))
    )
    SELECT
      id, ts, dur, source, track_id as trackId
    FROM timeline_results
    ORDER BY ts
  `;

  const engine = getEngine('search');
  const timelineQueryResults = await engine.query(query);
  const rows = await timelineQueryResults.numRows();

  const timeline: SearchTimelineResults = {
    count: rows,
    eventIds: new Int32Array(rows),
    tses: new BigInt64Array(rows),
    durs: new BigInt64Array(rows),
    sources: new Int8Array(rows),
    trackIds: new Int32Array(rows),
  };

  const it = timelineQueryResults.iter({
    id: NUM,
    ts: LONG,
    dur: LONG,
    source: NUM,
    trackId: NUM,
  });

  for (let row = 0; it.valid(); it.next(), ++row) {
    timeline.eventIds[row] = it.id;
    timeline.tses[row] = it.ts;
    timeline.durs[row] = it.dur;
    timeline.sources[row] = it.source;
    timeline.trackIds[row] = it.trackId;
  }

  const counts = (
    await engine.query(`
    SELECT
      (SELECT COUNT(DISTINCT id) FROM ${searchResultSqlTableName(searchId, 'slice')}) as slice,
      (SELECT COUNT(DISTINCT id) FROM ${searchResultSqlTableName(searchId, 'sched')}) as sched,
      (SELECT COUNT(DISTINCT id) FROM ${searchResultSqlTableName(searchId, 'thread_state')}) as thread_state,
      (SELECT COUNT(DISTINCT id) FROM ${searchResultSqlTableName(searchId, 'android_logs')}) as android_logs,
      (SELECT COUNT(DISTINCT id) FROM ${searchResultSqlTableName(searchId, 'process')}) as process,
      (SELECT COUNT(DISTINCT id) FROM ${searchResultSqlTableName(searchId, 'thread')}) as thread
  `)
  ).firstRow({
    slice: NUM,
    sched: NUM,
    thread_state: NUM,
    android_logs: NUM,
    process: NUM,
    thread: NUM,
  });

  return {
    searchQuery: search,
    id: searchId,
    timeline,
    totalCount: rows,
    counts: {
      slice: counts.slice,
      sched: counts.sched,
      thread_state: counts.thread_state,
      android_logs: counts.android_logs,
      process: counts.process,
      thread: counts.thread,
    },
    tracks: [],
  };
}
