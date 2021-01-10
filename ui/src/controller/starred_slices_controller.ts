import {Engine} from '../common/engine';
import {iter, NUM, STR, STR_NULL} from '../common/query_iterator';
import {TableViewSliceDetails} from '../frontend/globals';

import {Controller} from './controller';
import {globals} from './globals';

export interface StarredSlicesControllerArgs {
  engine: Engine;
}

export class StarredSlicesController extends Controller<'main'> {
  private starredSlices: Set<number>;

  constructor(private args: StarredSlicesControllerArgs) {
    super('main');
    this.starredSlices = new Set<number>();
  }

  async getStarredSlices(engine: Engine): Promise<TableViewSliceDetails[]> {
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
    from __starred_slices
    join slice s on __starred_slices.id = s.id
    left join thread_track on s.track_id = thread_track.id
    left join thread t on thread_track.utid = t.utid
    left join process p on t.upid = p.upid
    order by s.ts`;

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

  async runQuery(addedSlices: number[], removedSlices: number[]) {
    await this.args.engine.query(`create temp table if not exists
           __starred_slices
         (id int primary key)`);
    for (const sliceId of addedSlices) {
      await this.args.engine.query(
          `insert into __starred_slices values (${sliceId})`);
    }
    for (const sliceId of removedSlices) {
      await this.args.engine.query(
          `delete from __starred_slices where id=${sliceId}`);
    }
    await this.getStarredSlices(this.args.engine)
        .then(slices => globals.publish('StarredSlices', slices));
  }

  run() {
    const newStarredSlices = new Set(globals.state.starredSlices);
    const addedSlices = [...newStarredSlices].filter(
        sliceId => !this.starredSlices.has(sliceId));
    const removedSlices = [...this.starredSlices].filter(
        sliceId => !newStarredSlices.has(sliceId));
    if (addedSlices.length === 0 && removedSlices.length === 0) return;

    this.starredSlices = new Set(globals.state.starredSlices);

    this.runQuery(addedSlices, removedSlices);
  }
}
