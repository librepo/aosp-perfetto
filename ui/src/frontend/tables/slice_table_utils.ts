import {sqliteString} from '../../base/string_utils';
import {EngineLike} from '../../common/engine';
import {NUM, STR} from '../../common/query_result';
import {Slice, SlicesSqlData} from '../../common/state';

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
      slice.id,
      slice.track_id as trackId,
      slice.name,
      slice.category
      ${args.map(argColumn).join('')}
    from slice
    left join thread_track on slice.track_id = thread_track.id
    left join thread using (utid)
    left join process using (upid)
    where ${queryFilters.join(' and \n')}
  `;

  const results = await engine.query(query);
  const columns = results.columns();
  const data: SlicesSqlData = {
    slices: [],
    argumentNames: args,
  };

  for (let it = results.iter({
         id: NUM,
         trackId: NUM,
         name: STR,
         category: STR,
       });
       it.valid();
       it.next()) {
    const slice: Slice = {
      id: it.id,
      trackId: it.trackId,
      name: it.name,
      category: it.category,
      arguments: [],
    };

    for (let i = 0; i < args.length; i++) {
      // Magic number "4" is for count of columns before the arguments start.
      const argName = columns[i + 4];
      slice.arguments.push(it.get(argName));
    }

    data.slices.push(slice);
  }

  return data;
}
