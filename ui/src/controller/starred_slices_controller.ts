import {Engine} from '../common/engine';

import {Controller} from './controller';
import {globals} from './globals';
import {getSliceDetails} from './slice_details_controller';

export interface StarredSlicesControllerArgs {
  engine: Engine;
}

export class StarredSlicesController extends Controller<'main'> {
  private starredSlices: Set<number>;

  constructor(private args: StarredSlicesControllerArgs) {
    super('main');
    this.starredSlices = new Set<number>();
  }

  async runQuery(addedSlices: number[], removedSlices: number[]) {
    await this.args.engine.query(`create temp table if not exists
           __starred_slice_id
         (id int primary key)`);
    await this.args.engine.query(`create temp view if not exists
           __starred_slice
         AS 
           select * from slice
           join __starred_slice_id
           on slice.id = __starred_slice_id.id`);
    for (const sliceId of addedSlices) {
      await this.args.engine.query(
          `insert into __starred_slice_id values (${sliceId})`);
    }
    for (const sliceId of removedSlices) {
      await this.args.engine.query(
          `delete from __starred_slice_id where id=${sliceId}`);
    }
    const slices = await getSliceDetails(this.args.engine, '__starred_slice');
    globals.publish('StarredSlices', slices);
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
