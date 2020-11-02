import {Engine} from '../common/engine';
import {TableViewSliceDetails} from '../frontend/globals';

import {Controller} from './controller';
import {globals} from './globals';

export interface InterestingSlicesControllerArgs {
  engine: Engine;
}

export class InterestingSlicesController extends Controller<'main'> {
  private interestingSlices: Set<number>;

  constructor(private args: InterestingSlicesControllerArgs) {
    super('main');
    this.interestingSlices = new Set<number>();
  }

  async getInterestingSlices(engine: Engine): Promise<TableViewSliceDetails[]> {
    const res1 = await engine.query('select * from __interesting_slices');
    console.log(res1);

    const query = `
    select 
      s.category category,
      s.name name,
      s.ts timestamp,
      s.dur duration,
      s.id slice_id,
      s.track_id track_id,
      t.name || ' ' || t.tid thread_name, 
      p.name || ' ' || p.pid process_name,
      (select json_group_array(json_object(
         ifnull(a.key, 'k'), 
         ifnull(a.int_value, '') 
           || ifnull(a.string_value, '') 
           || ifnull(a.real_value, ''))) 
       from args a
       where a.arg_set_id = s.arg_set_id
      ) args
    from __interesting_slices 
    join slice s on __interesting_slices.id = s.id 
    join thread_track on s.track_id = thread_track.id
    join thread t on thread_track.utid = t.utid
    join process p on t.upid = p.upid
    order by s.ts`;

    const res = await engine.query(query);
    const slices = [];
    for (let i = 0; i < res.numRecords; ++i) {
      const category = res.columns[0].stringValues![i];
      const name = res.columns[1].stringValues![i];
      const timestamp = res.columns[2].longValues![i];
      const duration = res.columns[3].longValues![i];
      const sliceId = res.columns[4].longValues![i];
      const trackId = res.columns[5].longValues![i];
      const threadName = res.columns[6].stringValues![i];
      const processName = res.columns[7].stringValues![i];
      const args = res.columns[8].stringValues![i];

      slices.push({
        category,
        name,
        timestamp,
        duration,
        sliceId,
        trackId,
        threadName,
        processName,
        args,
      });
    }
    return slices;
  }

  run() {
    const newInterestingSlices = new Set(globals.state.interestingSlices);
    const addedSlices = [...newInterestingSlices].filter(
        sliceId => !this.interestingSlices.has(sliceId));
    const removedSlices = [...this.interestingSlices].filter(
        sliceId => !newInterestingSlices.has(sliceId));
    if (addedSlices.length === 0 && removedSlices.length === 0) return;

    this.interestingSlices = new Set(globals.state.interestingSlices);

    let promise: Promise<any> =
        this.args.engine.query(`create temp table if not exists 
           __interesting_slices 
         (id int primary key)`);
    for (const sliceId of addedSlices) {
      promise = promise.then(
          () => this.args.engine.query(
              `insert into __interesting_slices values (${sliceId})`));
    }
    for (const sliceId of removedSlices) {
      promise = promise.then(
          () => this.args.engine.query(
              `delete from __interesting_slices where id=${sliceId}`));
    }
    promise.then(() => this.getInterestingSlices(this.args.engine))
        .then(slices => globals.publish('InterestingSlices', slices));
  }
}
