import {Actions} from '../common/actions';
import {PIVOT_TABLE_FLAG} from '../frontend/keyboard_event_handler';

import {AreaSelectionHandler} from './area_selection_handler';
import {Controller} from './controller';
import {globals} from './globals';
import {Engine} from "../common/engine";

export class PivotTableReduxController extends Controller<{}> {
  areaSelectionHandler = new AreaSelectionHandler();
  engine: Engine;
  lastStartedQueryId: number;

  constructor(args: {engine: Engine}) {
    super({});
    this.engine = args.engine;
    this.lastStartedQueryId = 0;
  }

  run() {
    if (!PIVOT_TABLE_FLAG.get()) {
      return;
    }

    const selection = globals.state.currentSelection;
    const hasSelection = selection !== null;
    const [changed, areaSelection] = this.areaSelectionHandler.getAreaChange();
    if (changed && areaSelection !== undefined) {
      for (const track of areaSelection.tracks) {
        console.log(`selected track ${track}`);
      }
    }

    let state = globals.state.pivotTableRedux;
    if (state.queryId > this.lastStartedQueryId && state.query !== null) {
      const query = state.query;
      console.log(`executing query ${query}`);

      this.engine.query(query).then(async (result) => {
        try {
          await result.waitAllRows();
        }
        catch {
          // do nothing
        }

        const columns = result.columns();
        const rows = [];
        for (const it = result.iter({}); it.valid(); it.next()) {
          const o = new Map();
          for (const column of columns) {
            o.set(column, it.get(column));
          }
          rows.push(o);
        }
        console.log(rows);
      });
    }

    globals.dispatch(Actions.togglePivotTableRedux({enabled: hasSelection}));
  }
}