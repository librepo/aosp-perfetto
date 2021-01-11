import {Engine} from '../common/engine';
import {iter, NUM, STR, STR_NULL} from '../common/query_iterator';
import {TableViewSliceDetails} from '../frontend/globals';

// Table should be a name of the table with the same schema as 'slice', usually
// being a view over it.
export async function getSliceDetails(
    engine: Engine, table: string, limit = -1):
    Promise<TableViewSliceDetails[]> {
  const queryLimit = limit !== -1 ? `limit ${limit}` : '';

  const query = `
  select
    s.category category,
    s.name name,
    s.ts timestamp,
    s.dur duration,
    s.id sliceId,
    s.track_id trackId,
    t.name || ' ' || t.tid threadName,
    p.name || ' ' || p.pid processName,
    (select json_group_array(json_object(
       ifnull(a.key, 'k'),
       ifnull(a.int_value, '')
         || ifnull(a.string_value, '')
         || ifnull(a.real_value, '')))
     from args a
     where a.arg_set_id = s.arg_set_id
    ) args
  from ${table} s
  left join thread_track on s.track_id = thread_track.id
  left join thread t on thread_track.utid = t.utid
  left join process p on t.upid = p.upid
  order by s.ts
  ${queryLimit}`;

  const res = await engine.query(query);
  const it = iter(
      {
        'category': STR,
        'name': STR,
        'timestamp': NUM,
        'duration': NUM,
        'sliceId': NUM,
        'trackId': NUM,
        'threadName': STR_NULL,
        'processName': STR_NULL,
        'args': STR,
      },
      res);

  const slices = [];
  for (; it.valid(); it.next()) {
    slices.push({
      category: it.row.category,
      name: it.row.name,
      timestamp: it.row.timestamp,
      duration: it.row.duration,
      sliceId: it.row.sliceId,
      trackId: it.row.trackId,
      threadName: it.row.threadName || '',
      processName: it.row.processName || '',
      args: it.row.args,
    });
  }
  return slices;
}
