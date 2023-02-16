import {sqliteString} from '../../base/string_utils';
import {EngineLike} from '../../common/engine';
import {ColumnType} from '../../common/query_result';
import {SlicesSqlData} from '../../common/state';

function argColumn(argName: string) {
  const escaped = sqliteString(argName);
  return `, extract_arg(slice.arg_set_id, ${escaped}) as ${escaped}`;
}

export async function getSlices(
    engine: EngineLike, queryFilters: string[], args: string[]):
    Promise<SlicesSqlData> {
  const query = `
    select
      -- First two columns are slice and track ID respectively, and should be
      -- in sync with SlicesSqlData definition below.
      slice.id as 'ID',
      slice.track_id as 'Track ID',
      slice.name as 'Name',
      slice.category as 'Category'
      ${args.map(argColumn).join('')}
    from slice
    left join thread_track on slice.track_id = thread_track.id
    left join thread using (utid)
    left join process using (upid)
    where ${queryFilters.join(' and \n')}
  `;

  const results = await engine.query(query);
  const columns = results.columns();
  const data:
      SlicesSqlData = {columns, rows: [], sliceIdIndex: 0, trackIdIndex: 1};

  for (let it = results.iter({}); it.valid(); it.next()) {
    const row: ColumnType[] = [];
    for (const column of columns) {
      row.push(it.get(column));
    }
    data.rows.push(row);
  }

  return data;
}
